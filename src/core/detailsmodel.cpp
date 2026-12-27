#include "detailsmodel.h"

#include "packages.h"
#include "processmodel.h"
#include "sessions.h"
#include "text.h"

#include <KLocalizedString>
#include <QMetaEnum>

#include <functional>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace
{
QString processKey(const ProcessSample &process)
{
    return u"pid:%1:%2"_s.arg(process.pid).arg(process.startTime);
}

/** Of another user it is not known, but almost always it is the first word of its command. */
QString programOf(const ProcessSample &process)
{
    return !process.executable.isEmpty() ? process.executable : process.command.startsWith(u'/') ? process.command.section(u' ', 0, 0) : QString();
}

QString architectureName(ProcessSample::Architecture architecture)
{
    switch (architecture) {
    case ProcessSample::X64:
        return u"x64"_s;
    case ProcessSample::X86:
        return u"x86"_s;
    case ProcessSample::Arm64:
        return u"Arm64"_s;
    case ProcessSample::Arm:
        return u"Arm"_s;
    default:
        return {};
    }
}
}

DetailsModel::DetailsModel(const AppCatalog *catalog, Packages *packages, QObject *parent)
    : TableModel(parent)
    , m_catalog(catalog)
    , m_packages(packages)
{
    if (m_packages) {
        connect(m_packages, &Packages::changed, this, &DetailsModel::refresh);
    }
}

QString DetailsModel::priorityName(int priority)
{
    switch (priority) {
    case Idle:
        return i18nc("@item priority of a process", "Lowest (only spare CPU time)");
    case Low:
        return i18nc("@item priority of a process", "Low");
    case BelowNormal:
        return i18nc("@item priority of a process", "Below normal");
    case Normal:
        return i18nc("@item priority of a process", "Normal");
    case AboveNormal:
        return i18nc("@item priority of a process", "Above normal");
    case High:
        return i18nc("@item priority of a process", "High");
    case RealTime:
        return i18nc("@item priority of a process", "Realtime");
    }
    return {};
}

DetailsModel::Priority DetailsModel::priority(const ProcessSample &process)
{
    return process.realTime || process.niceness <= -16 ? RealTime
        : process.niceness <= -8                       ? High
        : process.niceness < 0                         ? AboveNormal
        : process.niceness == 0                        ? Normal
        : process.niceness < 10                        ? BelowNormal
                                                       : Low;
}

int DetailsModel::niceness(Priority priority)
{
    constexpr int values[] = {19, 19, 5, 0, -5, -10, -20};
    return values[priority];
}

DetailsModel::Priority DetailsModel::priorityOfWeight(int weight)
{
    return weight >= 1000 ? High : weight > 100 ? AboveNormal : weight == 100 ? Normal : weight > 10 ? BelowNormal : weight > 0 ? Low : Idle;
}

int DetailsModel::weight(Priority priority)
{
    // About three times more in each step, as with the niceness. The last one is as far as it goes.
    constexpr int values[] = {0, 10, 33, 100, 300, 1000, 10000};
    return values[priority];
}

const ControlGroup &DetailsModel::controlGroup(const QString &path) const
{
    auto known = m_controls.constFind(path);
    if (known == m_controls.cend()) {
        if (m_controls.size() > 5000) {
            m_controls.clear(); // those of programs that ended long ago
        }
        known = m_controls.insert(path, ControlGroup::parse(path));
    }
    return *known;
}

QString DetailsModel::nameOf(uint uid) const
{
    const QString name = m_catalog->user(uid);
    return showsAccountNames() ? Sessions::accountName(name) : name;
}

void DetailsModel::describe(Row &row, const ProcessSample &leader, const ControlGroup &control) const
{
    QString owner;
    if (!control.application.isEmpty()) {
        if (const auto app = m_catalog->app(control.application)) {
            owner = app->name;
            row.icon = app->icon;
        }
    } else if (!control.unit.isEmpty()) {
        owner = m_catalog->description(control.unit, control.manager == ControlGroup::User);
        row.service = control.unit.endsWith(".service"_L1) || control.unit == "init.scope"_L1;
    }
    // What an application or a service starts is not that application: a shell is still a shell.
    const QString program = programOf(row.process);
    const bool same = row.process.pid == leader.pid || (!program.isEmpty() && program == programOf(leader));
    row.description = same || !m_packages ? owner : m_packages->of(program).summary;
    if (!row.description.isEmpty()) {
        return;
    }
    // What Flatpak brings is in no package, but it belongs to the application. Of what the user has
    // installed on their own, only its name is known.
    if (!owner.isEmpty() && (same || !m_packages || program.isEmpty() || program.startsWith("/app/"_L1))) {
        row.description = owner;
    } else if (same && m_packages) {
        row.description = m_packages->of(program).summary;
    }
    if (row.description.isEmpty()) {
        row.description = row.process.name;
    }
}

void DetailsModel::rebuild()
{
    if (!m_snapshot) {
        return;
    }
    QHash<QString, const ProcessSample *> leaders;
    for (const ProcessSample &process : m_snapshot->processes) {
        const ProcessSample *&leader = leaders[controlGroup(process.cgroup).path];
        if (!leader || std::pair(process.startTime, process.pid) < std::pair(leader->startTime, leader->pid)) {
            leader = &process;
        }
    }

    // The kernel has hundreds of threads and nothing can be done with them: here they are one, as
    // in Windows. And so is the time when nobody is doing anything.
    Row kernel;
    kernel.key = u"kernel"_s;
    kernel.ours = true;
    kernel.process.kernel = true;
    kernel.process.pid = 2;
    kernel.process.name = i18nc("@item process, the threads of Linux itself", "System kernel");
    kernel.process.cpuTime = 0;
    kernel.description = i18nc("@info description of a process", "Threads of Linux itself");
    kernel.service = true;
    Row idle;
    idle.key = u"idle"_s;
    idle.ours = true;
    idle.service = true;
    idle.process.name = i18nc("@item process that stands for nobody working", "System Idle Process");
    idle.process.threads = m_snapshot->cpu.cores.size();
    idle.process.cpu = m_snapshot->interval > 0 ? std::max(0.0, 1 - m_snapshot->cpu.load.total) : 0;
    idle.description = i18nc("@info description of a process", "Percentage of time the processor is idle");

    QList<Row> rows;
    const auto add = [&](const Row &row) {
        if (TableModel::matches(row.process.name) || TableModel::matches(row.description) || QString::number(row.process.pid) == filter()) {
            rows.append(row);
        }
    };
    for (const ProcessSample &process : m_snapshot->processes) {
        if (process.kernel) {
            kernel.process.cpu += process.cpu;
            kernel.process.cpuTime += process.cpuTime;
            kernel.process.threads += process.threads;
            continue;
        }
        Row row;
        row.key = processKey(process);
        row.process = process;
        row.user = nameOf(process.uid);
        const ControlGroup &control = controlGroup(process.cgroup);
        describe(row, *leaders.value(control.path), control);
        add(row);
    }
    idle.user = kernel.user = nameOf(0);
    add(idle);
    if (kernel.process.threads > 0) {
        add(kernel);
    }
    std::ranges::sort(rows, std::bind_front(&DetailsModel::isLess, this));
    show(m_rows, rows);
}

bool DetailsModel::isLess(const Row &a, const Row &b) const
{
    const ProcessSample &p = a.process;
    const ProcessSample &q = b.process;
    int order = 0;
    switch (sortColumn()) {
    case Name:
        order = compareNames(p.name, q.name);
        break;
    case Pid:
        break;
    case Status:
        order = compare(p.stopped, q.stopped);
        break;
    case User:
        order = compareNames(a.user, b.user);
        break;
    case Session:
        order = compare(p.session, q.session);
        break;
    case Cpu:
        order = compare(p.cpu, q.cpu);
        break;
    case CpuTime:
        order = compare(p.cpuTime, q.cpuTime);
        break;
    case WorkingSet:
        order = compare(p.memory + p.sharedMemory, q.memory + q.sharedMemory);
        break;
    case Memory:
        order = compare(p.memory, q.memory);
        break;
    case SharedMemory:
        order = compare(p.sharedMemory, q.sharedMemory);
        break;
    case CommitSize:
        order = compare(p.committed, q.committed);
        break;
    case PageFaults:
        order = compare(p.pageFaults, q.pageFaults);
        break;
    case NewPageFaults:
        order = compare(p.newPageFaults, q.newPageFaults);
        break;
    case BasePriority:
        order = compare(int(priority(p)), int(priority(q)));
        break;
    case Handles:
        order = compare(p.handles, q.handles);
        break;
    case Threads:
        order = compare(p.threads, q.threads);
        break;
    case Reads:
        order = compare(p.reads, q.reads);
        break;
    case Writes:
        order = compare(p.writes, q.writes);
        break;
    case ReadBytes:
        order = compare(p.readBytes, q.readBytes);
        break;
    case WrittenBytes:
        order = compare(p.writtenBytes, q.writtenBytes);
        break;
    case Path:
        order = compareNames(p.executable, q.executable);
        break;
    case Command:
        order = compareNames(p.command, q.command);
        break;
    case Architecture:
        order = compare(int(p.architecture), int(q.architecture));
        break;
    case Elevated:
        order = compare(p.uid == 0, q.uid == 0);
        break;
    case Gpu:
        order = compare(p.gpu, q.gpu);
        break;
    case GpuEngine:
        order = compare(std::pair(p.gpuIndex, p.gpuEngine), std::pair(q.gpuIndex, q.gpuEngine));
        break;
    case GpuMemory:
        order = compare(p.gpuMemory, q.gpuMemory);
        break;
    case Description:
        order = compareNames(a.description, b.description);
        break;
    }
    if (order != 0) {
        return sortDescending() ? order > 0 : order < 0;
    }
    // Those that tie, always in the same order.
    return sortColumn() == Pid && sortDescending() ? p.pid > q.pid : p.pid < q.pid;
}

int DetailsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QString DetailsModel::keyAt(int row) const
{
    return m_rows[row].key;
}

bool DetailsModel::startsWithLargest(int column) const
{
    return (column >= Cpu && column <= WrittenBytes) || column == Gpu || column == GpuMemory;
}

QString DetailsModel::text(const Row &row, Column column) const
{
    const ProcessSample &process = row.process;
    switch (column) {
    case Name:
        return process.name;
    case Pid:
        return QString::number(process.pid);
    case Status:
        return process.stopped ? i18nc("@item state of a process", "Suspended") : i18nc("@item state of a process", "Running");
    case User:
        return row.user;
    case Session:
        return process.session < 0 ? QString() : QString::number(process.session);
    case Cpu:
        return Text::shortPercent(process.cpu);
    case CpuTime:
        return row.process.pid == 0 ? QString() : Text::clock(process.cpuTime / 1000);
    case Description:
        return row.description;
    case Gpu:
        return Text::shortPercent(process.gpu);
    case GpuEngine:
        return ProcessModel::engineName(process.gpuIndex, process.gpuEngine);
    case Threads:
        return Text::count(process.threads);
    default:
        break;
    }
    if (row.ours) {
        return {}; // the rest is not known, or means nothing
    }
    switch (column) {
    case WorkingSet:
        return Text::kilobytes(process.memory + process.sharedMemory);
    case Memory:
        return Text::kilobytes(process.memory);
    case SharedMemory:
        return Text::kilobytes(process.sharedMemory);
    case CommitSize:
        return Text::kilobytes(process.committed);
    case PageFaults:
        return Text::count(process.pageFaults);
    case NewPageFaults:
        return Text::count(process.newPageFaults);
    case BasePriority:
        return priorityName(priority(process));
    case Handles:
        return Text::count(process.handles);
    case Reads:
    case Writes:
    case ReadBytes:
    case WrittenBytes:
        // Only its owner can know.
        return !process.disk      ? u"—"_s
            : column == Reads     ? Text::count(process.reads)
            : column == Writes    ? Text::count(process.writes)
            : column == ReadBytes ? Text::count(process.readBytes)
                                  : Text::count(process.writtenBytes);
    case Path:
        return process.executable;
    case Command:
        return process.command.simplified(); // a row has only one line
    case Architecture:
        return architectureName(process.architecture);
    case Elevated:
        return process.uid == 0 ? i18nc("@item whether a process has all the privileges", "Yes")
                                : i18nc("@item whether a process has all the privileges", "No");
    case GpuMemory:
        return Text::kilobytes(process.gpuMemory);
    default:
        return {};
    }
}

QVariant DetailsModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Row &row = m_rows[index.row()];
    switch (role) {
    case KeyRole:
        return row.key;
    case IconRole:
        return row.icon;
    case ServiceRole:
        return row.service;
    case Qt::DisplayRole:
        return row.process.name;
    }
    const int column = role - ColumnRole;
    return column >= Name && column <= Description ? text(row, Column(column)) : QVariant();
}

QHash<int, QByteArray> DetailsModel::roleNames() const
{
    QHash<int, QByteArray> names{{KeyRole, "key"}, {IconRole, "icon"}, {ServiceRole, "service"}};
    const auto columns = QMetaEnum::fromType<Column>();
    for (int i = 0; i < columns.keyCount(); ++i) {
        QByteArray name = columns.key(i);
        name[0] = QChar::toLower(uint(name[0]));
        names.insert(int(ColumnRole) + columns.value(i), name);
    }
    return names;
}

void DetailsModel::selectProcess(qint64 pid)
{
    if (!m_snapshot) {
        return;
    }
    const auto found = std::ranges::find(m_snapshot->processes, pid, &ProcessSample::pid);
    if (found != m_snapshot->processes.cend()) {
        select(found->kernel ? u"kernel"_s : processKey(*found));
    }
}

QVariantMap DetailsModel::selection() const
{
    const int index = selectedRow();
    if (index < 0) {
        return {};
    }
    const Row &row = m_rows[index];
    const ProcessSample &process = row.process;
    const auto identity = [](const ProcessSample &process) {
        return QVariantMap{{u"pid"_s, process.pid}, {u"startTime"_s, process.startTime}};
    };
    // Those that it started, those that these did, and so on. The first ones go first.
    QVariantList tree;
    if (!row.ours) {
        QMultiHash<qint64, const ProcessSample *> children;
        for (const ProcessSample &other : m_snapshot->processes) {
            children.insert(other.parent, &other);
        }
        QSet<qint64> seen{process.pid};
        QList<const ProcessSample *> pending{&process};
        while (!pending.isEmpty()) {
            const ProcessSample *next = pending.takeFirst();
            tree << identity(*next);
            for (const ProcessSample *child : children.values(next->pid)) {
                if (!seen.contains(child->pid)) {
                    seen.insert(child->pid);
                    pending << child;
                }
            }
        }
    }
    const ControlGroup &control = controlGroup(process.cgroup);
    const bool service = control.unit.endsWith(".service"_L1) && control.application.isEmpty();
    const bool ofUser = control.manager == ControlGroup::User;
    return {
        {u"key"_s, row.key},
        {u"name"_s, process.name},
        {u"pid"_s, process.pid},
        {u"processes"_s, row.ours ? QVariantList() : QVariantList{identity(process)}},
        {u"tree"_s, tree},
        {u"canEnd"_s, !row.ours},
        {u"own"_s, process.uid == getuid()},
        {u"executable"_s, process.executable},
        {u"priority"_s, priority(process)},
        {u"canPrioritize"_s, !row.ours && !process.realTime},
        {u"service"_s, service ? (ofUser ? u"user:"_s : u"system:"_s) + control.unit : QString()},
    };
}
