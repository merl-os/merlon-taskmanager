#include "processmodel.h"

#include "sessions.h"
#include "text.h"

#include <KLazyLocalizedString>
#include <KLocalizedString>

#include <functional>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace
{
const QString s_kernelKey = u"kernel"_s;

QString processKey(const ProcessSample &process)
{
    return u"pid:%1:%2"_s.arg(process.pid).arg(process.startTime);
}

QString userKey(uint uid)
{
    return u"user:%1"_s.arg(uid);
}

QString sectionKey(ProcessModel::Section section)
{
    return u"section:%1"_s.arg(int(section));
}

/** Short enough for its column, and nothing if it is the usual one. */
QString priorityText(int priority)
{
    switch (priority) {
    case DetailsModel::Idle:
        return i18nc("@item state of an application", "Lowest priority");
    case DetailsModel::Low:
        return i18nc("@item state of an application", "Low priority");
    case DetailsModel::BelowNormal:
        return i18nc("@item state of an application, something less than the usual", "Less priority");
    case DetailsModel::AboveNormal:
        return i18nc("@item state of an application, something more than the usual", "More priority");
    case DetailsModel::High:
        return i18nc("@item state of an application", "High priority");
    }
    return {};
}

/** From 0 to 1, by steps, like the shades of a heat map. */
double step(double value, std::initializer_list<double> limits)
{
    int level = 0;
    for (const double limit : limits) {
        level += value >= limit ? 1 : 0;
    }
    return double(level) / limits.size();
}

QString withoutSuffix(QString id)
{
    if (id.endsWith(".desktop"_L1)) {
        id.chop(8);
    }
    return id;
}
}

void ProcessModel::Usage::add(const ProcessSample &process)
{
    cpu += process.cpu;
    memory += process.memory;
    if (process.disk) {
        disk = disk.value_or(0) + *process.disk;
    }
    network += process.network;
    gpuMemory += process.gpuMemory;
    if (process.gpu > 0 && process.gpu >= gpu) {
        gpuIndex = process.gpuIndex;
        gpuEngine = process.gpuEngine;
    }
    // Two processes cannot use the card at the same time, so their times do add up.
    gpu = std::min(1.0, gpu + process.gpu);
}

void ProcessModel::Usage::add(const Usage &other)
{
    cpu += other.cpu;
    memory += other.memory;
    if (other.disk) {
        disk = disk.value_or(0) + *other.disk;
    }
    network += other.network;
    gpuMemory += other.gpuMemory;
    if (other.gpu > 0 && other.gpu >= gpu) {
        gpuIndex = other.gpuIndex;
        gpuEngine = other.gpuEngine;
    }
    gpu = std::min(1.0, gpu + other.gpu);
}

ProcessModel::ProcessModel(const AppCatalog *catalog, Arrangement arrangement, QObject *parent)
    : TableModel(parent)
    , m_catalog(catalog)
    , m_arrangement(arrangement)
{
}

void ProcessModel::setWindows(const WindowsByProcess &windows, bool known)
{
    m_windows = windows;
    m_windowsKnown = known;
    if (!isFrozen()) {
        refresh();
    }
}

QHash<QString, ProcessModel::Group> ProcessModel::group() const
{
    QHash<qint64, const ProcessSample *> byPid;
    for (const ProcessSample &process : m_snapshot->processes) {
        byPid.insert(process.pid, &process);
    }

    struct Belonging {
        QString key;
        QString application;
        ControlGroup control;
        bool byWindow = false; ///< it left the group that systemd gave it
    };
    QHash<qint64, Belonging> belongings;
    const std::function<const Belonging &(const ProcessSample &)> find = [&](const ProcessSample &process) -> const Belonging & {
        if (const auto known = belongings.constFind(process.pid); known != belongings.cend()) {
            return *known;
        }
        Belonging result;
        result.control = ControlGroup::parse(process.cgroup);
        if (process.kernel) {
            result.key = s_kernelKey;
        } else if (!result.control.application.isEmpty()) {
            const auto app = m_catalog->app(result.control.application);
            result.application = app ? app->id : result.control.application;
        }
        // What is started from a terminal stays in its control group, but if it has windows of
        // its own it is another application, together with what it starts.
        QString windowed;
        for (const WindowInfo &window : m_windows.value(process.pid)) {
            const auto app = m_catalog->app(withoutSuffix(window.application));
            if (app && app->id != result.application) {
                windowed = app->id;
                break;
            }
        }
        const ProcessSample *parent = byPid.value(process.parent);
        if (!windowed.isEmpty()) {
            result.application = windowed;
            result.byWindow = true;
        } else if (parent && !process.kernel
                   && parent->cgroup == process.cgroup
                   // Always so, except if its pid was given to another one while reading: that could go round for ever.
                   && std::pair(parent->startTime, parent->pid) < std::pair(process.startTime, process.pid)) {
            const Belonging inherited = find(*parent);
            if (inherited.byWindow) {
                result.application = inherited.application;
                result.byWindow = true;
            }
        }
        if (result.key.isEmpty()) {
            result.key = !result.application.isEmpty() ? u"app:%1:%2"_s.arg(process.uid).arg(result.application)
                : !result.control.path.isEmpty()       ? u"unit:"_s + result.control.path
                                                       : processKey(process);
        }
        return *belongings.insert(process.pid, result);
    };

    QHash<QString, Group> groups;
    QHash<QString, ControlGroup> controls;
    for (const ProcessSample &process : m_snapshot->processes) {
        const Belonging belonging = find(process);
        Group &group = groups[belonging.key];
        if (group.processes.isEmpty()) {
            group.row.key = belonging.key;
            ControlGroup control = belonging.control;
            control.application = belonging.application;
            controls.insert(belonging.key, control);
        }
        group.processes.append(&process);
        group.row.usage.add(process);
        group.windows.append(m_windows.value(process.pid));
        if (!belonging.byWindow && !belonging.control.path.isEmpty()) {
            group.units.insert(belonging.control.path);
            if (belonging.control.manager == ControlGroup::User && !group.userUnits.contains(belonging.control.unit)) {
                group.userUnits.append(belonging.control.unit);
            }
        }
        controls[belonging.key].autostarted &= belonging.control.autostarted;
    }
    for (Group &group : groups) {
        describe(group, controls.value(group.row.key));
        finish(group);
    }
    return groups;
}

void ProcessModel::describe(Group &group, const ControlGroup &control) const
{
    // The oldest one whose parent is not in the group. For a window, it is the one that has it.
    for (const ProcessSample *process : std::as_const(group.processes)) {
        const bool better = !group.leader || (m_windows.contains(process->pid) && !m_windows.contains(group.leader->pid))
            || (m_windows.contains(process->pid) == m_windows.contains(group.leader->pid)
                && std::pair(process->startTime, process->pid) < std::pair(group.leader->startTime, group.leader->pid));
        group.leader = better ? process : group.leader;
    }

    Row &row = group.row;
    const std::optional<AppCatalog::App> app = m_catalog->app(control.application);
    if (row.key == s_kernelKey) {
        row.name = i18nc("@item process, the threads of Linux itself", "System kernel");
        group.section = System;
    } else if (!control.application.isEmpty()) {
        row.name = app ? app->name : control.application.section(u'.', -1);
        row.icon = app ? app->icon : QString();
        const bool open = m_windowsKnown ? !group.windows.isEmpty() : app && !app->hidden && !control.autostarted;
        group.section = open ? Apps : Background;
    } else {
        const bool ofUser = control.manager == ControlGroup::User;
        const QString description = control.unit.isEmpty() ? QString() : m_catalog->description(control.unit, ofUser);
        row.name = !description.isEmpty()                                     ? description
            : control.unit.isEmpty() || control.unit.startsWith("libpod-"_L1) ? group.leader->name
                                                                              : control.unit.section(u'.', 0, -2);
        // session.slice has the parts of the desktop, which are not to be ended lightly.
        const bool essential = !ofUser || control.slice == "session.slice"_L1 || control.unit == "init.scope"_L1;
        group.section = !group.windows.isEmpty() ? Apps : essential ? System : Background;
    }
    row.service = row.key == s_kernelKey || control.unit.endsWith(".service"_L1) || control.unit == "init.scope"_L1;
}

void ProcessModel::finish(Group &group) const
{
    Row &row = group.row;
    const bool several = group.processes.size() > 1;
    // The kernel's threads are hundreds and there is nothing to do with them.
    row.expandable = row.key != s_kernelKey && (several || !group.windows.isEmpty());
    row.expanded = row.expandable && m_expanded.contains(row.key);
    row.count = several && row.key != s_kernelKey ? group.processes.size() : 0;
    row.pid = several ? 0 : group.leader->pid;
    row.command = several ? QString() : group.leader->command;

    const auto &units = m_snapshot->units;
    bool unknownDisk = false;
    bool stopped = row.key != s_kernelKey;
    for (const ProcessSample *process : std::as_const(group.processes)) {
        unknownDisk |= !process->disk && !process->kernel;
        stopped &= process->stopped;
    }
    bool frozen = !group.units.isEmpty();
    std::optional<int> common; // the priority of those already seen
    double disk = 0;
    for (const QString &path : std::as_const(group.units)) {
        const UnitSample unit = units.value(path);
        const int priority = DetailsModel::priorityOfWeight(unit.weight.value_or(100));
        row.priority = common.value_or(priority) == priority ? priority : -1;
        common = row.priority;
        frozen &= unit.frozen;
        disk += unit.disk.value_or(0);
    }
    if (unknownDisk && !group.units.isEmpty()) {
        row.usage.disk = disk;
    } else if (row.key == s_kernelKey) {
        row.usage.disk = 0;
    }
    row.state = stopped || frozen ? Suspended : Running;
}

QString ProcessModel::processName(const ProcessSample &process) const
{
    // Browsers, and what is made with them, say what each of their processes is for.
    static const QHash<QString, KLazyLocalizedString> types{
        {u"renderer"_s, kli18nc("@item kind of process of a browser", "Tab or window")},
        {u"gpu-process"_s, kli18nc("@item kind of process of a browser", "Graphics")},
        {u"utility"_s, kli18nc("@item kind of process of a browser", "Utility")},
        {u"zygote"_s, kli18nc("@item kind of process of a browser", "Launcher")},
        {u"broker"_s, kli18nc("@item kind of process of a browser", "Broker")},
    };
    const qsizetype at = process.command.indexOf(" --type="_L1);
    if (at >= 0) {
        const auto type = types.constFind(process.command.sliced(at + 8).section(u' ', 0, 0));
        if (type != types.cend()) {
            return i18nc("@item name of a process and what it is for", "%1 (%2)", process.name, type->toString());
        }
    }
    return process.name;
}

bool ProcessModel::isLess(const Row &a, const Row &b) const
{
    int order = 0;
    switch (sortColumn()) {
    case Name:
        break;
    case Status:
        order = a.state != b.state ? compare(int(a.state), int(b.state)) : compare(a.priority, b.priority);
        break;
    case Pid:
        order = compare(a.pid, b.pid);
        break;
    case Command:
        order = compareNames(a.command, b.command);
        break;
    case Cpu:
        order = compare(a.usage.cpu, b.usage.cpu);
        break;
    case Memory:
        order = compare(a.usage.memory, b.usage.memory);
        break;
    case Disk:
        order = compare(a.usage.disk.value_or(-1), b.usage.disk.value_or(-1));
        break;
    case Network:
        order = compare(a.usage.network, b.usage.network);
        break;
    case Gpu:
        order = compare(a.usage.gpu, b.usage.gpu);
        break;
    case GpuEngine:
        order = compareNames(engineName(a.usage.gpuIndex, a.usage.gpuEngine), engineName(b.usage.gpuIndex, b.usage.gpuEngine));
        break;
    case GpuMemory:
        order = compare(a.usage.gpuMemory, b.usage.gpuMemory);
        break;
    }
    if (order != 0) {
        return sortDescending() ? order > 0 : order < 0;
    }
    // Those that tie are always in the same order, so that they do not dance.
    const int names = compareNames(a.name, b.name);
    if (names != 0) {
        return sortColumn() == Name && sortDescending() ? names > 0 : names < 0;
    }
    return a.key < b.key;
}

bool ProcessModel::matches(const Group &group) const
{
    if (TableModel::matches(group.row.name)) {
        return true;
    }
    return std::ranges::any_of(group.processes, [this](const ProcessSample *process) {
        return !process->kernel && (TableModel::matches(process->name) || QString::number(process->pid) == filter());
    });
}

void ProcessModel::appendGroup(QList<Row> &rows, const Group &group) const
{
    rows.append(group.row);
    if (!group.row.expanded) {
        return;
    }
    QList<Row> inside;
    if (group.processes.size() > 1) {
        for (const ProcessSample *process : group.processes) {
            Row row;
            row.key = processKey(*process);
            row.kind = ProcessRow;
            row.inside = true;
            row.icon = group.row.icon;
            row.service = group.row.service;
            row.name = processName(*process);
            row.pid = process->pid;
            row.command = process->command;
            row.state = process->stopped ? Suspended : Running;
            row.usage.add(*process);
            inside.append(row);
        }
        std::ranges::sort(inside, std::bind_front(&ProcessModel::isLess, this));
    } else {
        for (int i = 0; i < group.windows.size(); ++i) {
            Row row;
            row.key = u"window:%1:%2"_s.arg(group.row.key).arg(i);
            row.kind = WindowRow;
            row.inside = true;
            row.icon = group.row.icon;
            row.name = group.windows[i].title;
            row.pid = group.leader->pid;
            inside.append(row);
        }
    }
    rows.append(inside);
}

void ProcessModel::rebuild()
{
    if (!m_snapshot) {
        return;
    }
    m_groups = group();
    show(m_rows, m_arrangement == ByUser ? users() : applications());
}

QList<ProcessModel::Row> ProcessModel::applications() const
{
    QList<const Group *> visible;
    for (const Group &group : m_groups) {
        if (matches(group)) {
            visible.append(&group);
        }
    }
    std::ranges::sort(visible, [this](const Group *a, const Group *b) {
        return m_groupedByType && a->section != b->section ? a->section < b->section : isLess(a->row, b->row);
    });

    QList<Row> rows;
    int header = -1;
    Section section = Apps;
    for (const Group *group : std::as_const(visible)) {
        if (m_groupedByType && (header < 0 || group->section != section)) {
            section = group->section;
            header = rows.size();
            Row row;
            row.key = sectionKey(section);
            row.kind = SectionRow;
            row.name = section == Apps  ? i18nc("@title:group of processes", "Apps")
                : section == Background ? i18nc("@title:group of processes", "Background processes")
                                        : i18nc("@title:group of processes", "System processes");
            rows.append(row);
        }
        if (header >= 0) {
            ++rows[header].count;
        }
        appendGroup(rows, *group);
    }
    return rows;
}

QList<ProcessModel::Row> ProcessModel::users() const
{
    QHash<uint, QList<const Group *>> belongings;
    for (const Group &group : m_groups) {
        belongings[group.leader->uid].append(&group);
    }
    QList<Row> users;
    QHash<QString, QList<Row>> inside;
    for (const UserSample &user : m_snapshot->users) {
        Row row;
        row.key = userKey(user.uid);
        row.kind = UserRow;
        row.name = showsAccountNames() ? Sessions::accountName(user.name) : user.fullName.isEmpty() ? user.name : user.fullName;
        row.icon = user.picture;
        row.disconnected = !user.connected;
        const bool named = TableModel::matches(row.name) || TableModel::matches(user.name);
        QList<Row> &groups = inside[row.key];
        for (const Group *group : belongings.value(user.uid)) {
            row.count += group->processes.size();
            row.usage.add(group->row.usage);
            if (matches(*group)) {
                // Here it is not opened any further.
                Row &child = groups.emplaceBack(group->row);
                child.inside = true;
                child.expandable = false;
                child.expanded = false;
            }
        }
        if (!named && groups.isEmpty()) {
            continue;
        }
        row.expandable = !groups.isEmpty();
        // What is being looked for is inside.
        row.expanded = row.expandable && (m_expanded.contains(row.key) || !filter().isEmpty());
        std::ranges::sort(groups, std::bind_front(&ProcessModel::isLess, this));
        users.append(row);
    }
    std::ranges::sort(users, std::bind_front(&ProcessModel::isLess, this));
    QList<Row> rows;
    for (const Row &user : std::as_const(users)) {
        rows.append(user);
        if (user.expanded) {
            rows.append(inside.value(user.key));
        }
    }
    return rows;
}

QString ProcessModel::keyAt(int row) const
{
    return m_rows[row].key;
}

bool ProcessModel::canSelect(int row) const
{
    return m_rows[row].kind != SectionRow;
}

bool ProcessModel::startsWithLargest(int column) const
{
    return column >= Cpu;
}

int ProcessModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

double ProcessModel::diskCapacity() const
{
    // Windows compares with what the disk is doing: a disk has no fixed top speed.
    double busiest = 0;
    for (const DiskSample &disk : m_snapshot->disks) {
        busiest = std::max(busiest, disk.active > 0 ? (disk.read + disk.write) / disk.active : 0);
    }
    return busiest;
}

double ProcessModel::networkCapacity() const
{
    double fastest = 0;
    for (const NetworkSample &network : m_snapshot->networks) {
        fastest = std::max(fastest, network.speed / 8);
    }
    return fastest;
}

double ProcessModel::heat(const Row &row, Column column) const
{
    const Usage &usage = row.usage;
    const double memory = m_snapshot->memory.total > 0 ? double(usage.memory) / m_snapshot->memory.total : 0;
    switch (column) {
    case Cpu:
        return step(usage.cpu, {0.0005, 0.005, 0.03, 0.10, 0.25, 0.50});
    case Memory:
        return step(memory, {0.003, 0.01, 0.03, 0.06, 0.12, 0.25});
    case Disk:
        return step(usage.disk.value_or(0), {50e3, 1e6, 10e6, 50e6, 200e6, 500e6});
    case Network:
        return step(usage.network * 8, {50e3, 1e6, 10e6, 50e6, 200e6, 500e6});
    case Gpu:
        return step(usage.gpu, {0.005, 0.02, 0.05, 0.15, 0.30, 0.60});
    case GpuMemory:
        return step(usage.gpuMemory, {50e6, 200e6, 500e6, 1e9, 2e9, 4e9});
    default:
        return 0;
    }
}

QString ProcessModel::text(const Usage &usage, Column column) const
{
    const auto fraction = [](double value, double whole) {
        return Text::percent(whole > 0 ? std::min(1.0, value / whole) : 0, 1);
    };
    switch (column) {
    case Cpu:
        return Text::percent(usage.cpu, 1);
    case Memory:
        return m_memoryAsPercent ? fraction(usage.memory, m_snapshot->memory.total) : Text::megabytes(usage.memory);
    case Disk:
        return !usage.disk ? u"—"_s : m_diskAsPercent ? fraction(*usage.disk, diskCapacity()) : Text::diskRate(*usage.disk);
    case Network:
        return m_networkAsPercent ? fraction(usage.network, networkCapacity()) : Text::networkRate(usage.network);
    case Gpu:
        return Text::percent(usage.gpu, 1);
    case GpuMemory:
        return Text::megabytes(usage.gpuMemory);
    default:
        return {};
    }
}

QString ProcessModel::engineName(int gpu, int engine)
{
    if (gpu < 0 || engine < 0) {
        return {};
    }
    const QString name = engine == GpuSample::Encoder ? i18nc("@item part of a graphics card", "Video encode")
        : engine == GpuSample::Decoder                ? i18nc("@item part of a graphics card", "Video decode")
                                                      : i18nc("@item part of a graphics card", "3D");
    return i18nc("@item graphics card number %1 and which part of it is used", "GPU %1 - %2", gpu, name);
}

QVariant ProcessModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Row &row = m_rows[index.row()];
    const bool measured = row.kind != SectionRow && row.kind != WindowRow;
    const auto value = [&](Column column) {
        return measured ? text(row.usage, column) : QString();
    };
    const auto warmth = [&](Column column) {
        return measured ? heat(row, column) : 0;
    };
    switch (role) {
    case KeyRole:
        return row.key;
    case KindRole:
        return row.kind;
    case Qt::DisplayRole:
    case NameRole:
        return row.name;
    case CountRole:
        return row.count;
    case IconRole:
        return row.icon;
    case ServiceRole:
        return row.service;
    case ExpandableRole:
        return row.expandable;
    case ExpandedRole:
        return row.expanded;
    case InsideRole:
        return row.inside;
    case StateRole:
        return row.state;
    case StatusRole:
        return row.disconnected      ? i18nc("@item state of a session", "Disconnected")
            : row.state == Suspended ? i18nc("@item state of a process", "Suspended")
                                     : priorityText(row.priority);
    case PidRole:
        return row.pid > 0 && row.kind != WindowRow ? QString::number(row.pid) : QString();
    case CommandRole:
        return row.command.simplified();
    case CpuRole:
        return value(Cpu);
    case CpuHeatRole:
        return warmth(Cpu);
    case MemoryRole:
        return value(Memory);
    case MemoryHeatRole:
        return warmth(Memory);
    case DiskRole:
        return value(Disk);
    case DiskHeatRole:
        return warmth(Disk);
    case NetworkRole:
        return value(Network);
    case NetworkHeatRole:
        return warmth(Network);
    case GpuRole:
        return value(Gpu);
    case GpuHeatRole:
        return warmth(Gpu);
    case GpuEngineRole:
        return measured ? engineName(row.usage.gpuIndex, row.usage.gpuEngine) : QString();
    case GpuMemoryRole:
        return value(GpuMemory);
    case GpuMemoryHeatRole:
        return warmth(GpuMemory);
    }
    return {};
}

QHash<int, QByteArray> ProcessModel::roleNames() const
{
    return {
        {KeyRole, "key"},
        {KindRole, "kind"},
        {NameRole, "name"},
        {CountRole, "count"},
        {IconRole, "icon"},
        {ServiceRole, "service"},
        {ExpandableRole, "expandable"},
        {ExpandedRole, "expanded"},
        {InsideRole, "inside"},
        {StateRole, "state"},
        {StatusRole, "status"},
        {PidRole, "pid"},
        {CommandRole, "command"},
        {CpuRole, "cpu"},
        {CpuHeatRole, "cpuHeat"},
        {MemoryRole, "memory"},
        {MemoryHeatRole, "memoryHeat"},
        {DiskRole, "disk"},
        {DiskHeatRole, "diskHeat"},
        {NetworkRole, "network"},
        {NetworkHeatRole, "networkHeat"},
        {GpuRole, "gpu"},
        {GpuHeatRole, "gpuHeat"},
        {GpuEngineRole, "gpuEngine"},
        {GpuMemoryRole, "gpuMemory"},
        {GpuMemoryHeatRole, "gpuMemoryHeat"},
    };
}

bool ProcessModel::isGroupedByType() const
{
    return m_groupedByType;
}

void ProcessModel::setGroupedByType(bool grouped)
{
    if (grouped != m_groupedByType) {
        m_groupedByType = grouped;
        refresh();
        Q_EMIT groupedByTypeChanged();
    }
}

void ProcessModel::setMemoryAsPercent(bool percent)
{
    m_memoryAsPercent = percent;
    refresh();
    Q_EMIT unitsChanged();
}

void ProcessModel::setDiskAsPercent(bool percent)
{
    m_diskAsPercent = percent;
    refresh();
    Q_EMIT unitsChanged();
}

void ProcessModel::setNetworkAsPercent(bool percent)
{
    m_networkAsPercent = percent;
    refresh();
    Q_EMIT unitsChanged();
}

QVariantMap ProcessModel::totals() const
{
    if (!m_snapshot) {
        return {};
    }
    const MemorySample &memory = m_snapshot->memory;
    double disk = 0;
    for (const DiskSample &sample : m_snapshot->disks) {
        disk = std::max(disk, sample.active);
    }
    double network = 0;
    for (const NetworkSample &sample : m_snapshot->networks) {
        network = std::max(network, sample.speed > 0 ? std::max(sample.received, sample.sent) * 8 / sample.speed : 0);
    }
    double gpu = 0;
    double gpuMemory = 0;
    for (const GpuSample &sample : m_snapshot->gpus) {
        gpu = std::max(gpu, sample.load());
        gpuMemory = std::max(gpuMemory, sample.memory > 0 ? double(sample.usedMemory) / sample.memory : 0);
    }
    return {
        {u"cpu"_s, Text::percent(m_snapshot->cpu.load.total)},
        {u"memory"_s, Text::percent(memory.total > 0 ? double(memory.used()) / memory.total : 0)},
        {u"disk"_s, Text::percent(disk)},
        {u"network"_s, Text::percent(network)},
        {u"gpu"_s, Text::percent(gpu)},
        {u"gpuMemory"_s, Text::percent(gpuMemory)},
    };
}

void ProcessModel::toggle(const QString &key)
{
    setExpanded(key, !m_expanded.contains(key));
}

void ProcessModel::setExpanded(const QString &key, bool expanded)
{
    if (expanded == m_expanded.contains(key)) {
        return;
    }
    if (expanded) {
        m_expanded.insert(key);
    } else {
        m_expanded.remove(key);
    }
    refresh();
}

void ProcessModel::expandAll()
{
    for (const Group &group : std::as_const(m_groups)) {
        if (group.row.expandable) {
            m_expanded.insert(group.row.key);
        }
    }
    for (const Row &row : std::as_const(m_rows)) {
        if (row.kind == UserRow) {
            m_expanded.insert(row.key);
        }
    }
    refresh();
}

void ProcessModel::collapseAll()
{
    m_expanded.clear();
    refresh();
}

QVariantMap ProcessModel::selection() const
{
    const int index = selectedRow();
    if (index < 0) {
        return {};
    }
    if (m_rows[index].kind == UserRow) {
        const Row &row = m_rows[index];
        const auto user = std::ranges::find(m_snapshot->users, row.key, [](const UserSample &user) {
            return userKey(user.uid);
        });
        return {
            {u"key"_s, row.key},
            {u"kind"_s, row.kind},
            {u"name"_s, row.name},
            {u"expandable"_s, row.expandable},
            {u"expanded"_s, row.expanded},
            {u"session"_s, user == m_snapshot->users.cend() ? QString() : user->session},
            {u"own"_s, user != m_snapshot->users.cend() && user->uid == getuid()},
            {u"canDisconnect"_s, !row.disconnected},
        };
    }
    // The row of a process or a window comes after that of its group.
    int owner = index;
    while (owner > 0 && m_rows[owner].kind != GroupRow) {
        --owner;
    }
    const Row &row = m_rows[index];
    const auto group = m_groups.constFind(m_rows[owner].key);
    if (group == m_groups.cend()) {
        return {};
    }
    QVariantList processes;
    QVariantList pids;
    QString executable;
    for (const ProcessSample *process : group->processes) {
        if (row.kind == ProcessRow && process->pid != row.pid) {
            continue;
        }
        pids << process->pid;
        processes << QVariantMap{{u"pid"_s, process->pid}, {u"startTime"_s, process->startTime}};
        if (row.kind == ProcessRow || process == group->leader) {
            executable = process->executable;
        }
    }
    const bool kernel = row.key == s_kernelKey;
    return {
        {u"key"_s, row.key},
        {u"kind"_s, row.kind},
        {u"name"_s, row.kind == WindowRow ? m_rows[owner].name : row.name},
        {u"processes"_s, kernel ? QVariantList() : processes},
        {u"pids"_s, kernel ? QVariantList() : pids},
        {u"pid"_s,
         kernel                       ? 0
             : row.kind == ProcessRow ? row.pid
                                      : group->leader->pid},
        {u"executable"_s, executable},
        {u"expandable"_s, row.expandable},
        {u"expanded"_s, row.expanded},
        {u"hasWindows"_s, !group->windows.isEmpty()},
        {u"canEnd"_s, !kernel},
        {u"critical"_s, group->section == System},
        // systemd does it, and for the whole application: a single process could not go back to
        // normal without a password.
        {u"canPrioritize"_s, row.kind == GroupRow && !group->userUnits.isEmpty() && group->section != System},
        {u"units"_s, group->userUnits},
        {u"priority"_s, group->row.priority},
    };
}
