#include "performance.h"

#include "text.h"

#include <KLocalizedString>
#include <QLocale>

using namespace Qt::StringLiterals;

namespace
{
QVariantMap entry(const QString &label, const QString &value)
{
    return {{u"label"_s, label}, {u"value"_s, value}};
}

/** What is not known is not shown. */
void addFact(QVariantList &facts, const QString &label, const QString &value)
{
    if (!value.isEmpty()) {
        facts.append(entry(label, value));
    }
}

QString count(qint64 number)
{
    // Windows does not separate thousands here.
    return QString::number(number);
}

QString yesOrNo(bool yes)
{
    return yes ? i18nc("@item answer", "Yes") : i18nc("@item answer", "No");
}

QString degrees(double temperature)
{
    return temperature > 0 ? i18nc("@item temperature", "%1 °C", QLocale().toString(temperature, 'f', 0)) : QString();
}

/** The next "round" speed, so that the graph does not change its scale all the time. */
double roundUp(double value, double least)
{
    double limit = least;
    static constexpr double steps[] = {2, 2.5, 2}; // 1, 2, 5, 10…
    for (int i = 0; limit < value; ++i) {
        limit *= steps[i % 3];
    }
    return limit;
}

double highest(const History &history)
{
    double result = 0;
    for (const QList<double> &values : {history.values, history.second}) {
        for (const double value : values) {
            result = std::max(result, value);
        }
    }
    return result;
}
}

void History::add(double value, double other)
{
    ++added;
    values.append(value);
    if (values.size() > Length) {
        values.removeFirst();
    }
    if (hasSecond) {
        second.append(other);
        if (second.size() > Length) {
            second.removeFirst();
        }
    }
    // Whoever calls it says that it has changed when it is done with the rest.
}

Resource::Resource(Kind kind, const QString &id, QObject *parent)
    : QObject(parent)
    , thumbnail(new History(this))
    , m_id(id)
    , m_kind(kind)
{
}

QString Resource::id() const
{
    return m_id;
}

Resource::Kind Resource::kind() const
{
    return m_kind;
}

QString Resource::toText() const
{
    QString text = title + u"\n\n\t"_s + model + u"\n\n"_s;
    for (const QVariantList &list : {facts, figures}) {
        for (const QVariant &item : list) {
            const QVariantMap map = item.toMap();
            text += u'\t' + map[u"label"_s].toString() + u'\t' + map[u"value"_s].toString() + u'\n';
        }
        text += u'\n';
    }
    return text.trimmed() + u'\n';
}

QList<Resource *> Performance::resources() const
{
    return m_resources;
}

Resource *Performance::resource(Resource::Kind kind, const QString &id)
{
    auto found = std::ranges::find(m_resources, id, &Resource::id);
    Resource *result = found == m_resources.end() ? new Resource(kind, id, this) : *found;
    m_seen.append(result);
    return result;
}

void Performance::setSnapshot(const SnapshotPtr &snapshot)
{
    if (snapshot->interval <= 0) {
        return; // without rates there is nothing to draw
    }
    m_seen.clear();
    updateCpu(snapshot->cpu);
    updateMemory(snapshot->memory);
    for (int i = 0; i < snapshot->disks.size(); ++i) {
        updateDisk(snapshot->disks[i], i);
    }
    for (const NetworkSample &network : snapshot->networks) {
        updateNetwork(network);
    }
    for (int i = 0; i < snapshot->gpus.size(); ++i) {
        updateGpu(snapshot->gpus[i], i);
    }
    if (m_seen == m_resources) {
        return;
    }
    const QList<Resource *> before = std::exchange(m_resources, m_seen);
    Q_EMIT resourcesChanged();
    for (Resource *old : before) {
        if (!m_resources.contains(old)) {
            old->deleteLater();
        }
    }
}

namespace
{
void notify(Resource *resource)
{
    Q_EMIT resource->thumbnail->changed();
    for (History *history : std::as_const(resource->graphs)) {
        Q_EMIT history->changed();
    }
    for (History *history : std::as_const(resource->cells)) {
        Q_EMIT history->changed();
    }
    Q_EMIT resource->changed();
}

History *addGraph(Resource *resource, QList<History *> &list, const QString &label, bool second = false)
{
    auto history = new History(resource);
    history->label = label;
    history->hasSecond = second;
    list.append(history);
    return history;
}
}

void Performance::updateCpu(const CpuSample &cpu)
{
    Resource *page = resource(Resource::Cpu, u"cpu"_s);
    if (page->graphs.isEmpty()) {
        page->title = i18nc("@title processor", "CPU");
        addGraph(page, page->graphs, i18nc("@label of a graph", "% Utilization"), true)->ceiling = Text::percent(1);
    }
    if (page->cells.size() != cpu.cores.size()) {
        qDeleteAll(page->cells);
        page->cells.clear();
        for (int i = 0; i < cpu.cores.size(); ++i) {
            addGraph(page, page->cells, i18nc("@info:tooltip processor number", "CPU %1", i), true);
        }
        Q_EMIT page->graphsChanged();
    }
    page->model = cpu.model;
    page->thumbnail->add(cpu.load.total);
    page->graphs[0]->add(cpu.load.total, cpu.load.kernel);
    for (int i = 0; i < cpu.cores.size(); ++i) {
        page->cells[i]->add(cpu.cores[i].total, cpu.cores[i].kernel);
        page->cells[i]->current = Text::percent(cpu.cores[i].total);
    }
    page->summary = {cpu.frequency > 0 ? Text::percent(cpu.load.total) + u"  "_s + Text::frequency(cpu.frequency) : Text::percent(cpu.load.total)};

    page->figures = {
        entry(i18nc("@label of the processor", "Utilization"), Text::percent(cpu.load.total)),
        entry(i18nc("@label of the processor", "Speed"), cpu.frequency > 0 ? Text::frequency(cpu.frequency) : u"—"_s),
        entry(i18nc("@label number of them", "Processes"), count(cpu.processes)),
        entry(i18nc("@label number of them", "Threads"), count(cpu.threads)),
        entry(i18nc("@label number of open files", "Handles"), count(cpu.handles)),
        entry(i18nc("@label since the computer was started", "Up time"), Text::uptime(cpu.uptime)),
    };
    page->facts.clear();
    addFact(page->facts, i18nc("@label of the processor", "Base speed:"), cpu.baseFrequency > 0 ? Text::frequency(cpu.baseFrequency) : QString());
    addFact(page->facts, i18nc("@label number of processors", "Sockets:"), count(cpu.sockets));
    addFact(page->facts, i18nc("@label number of them", "Cores:"), count(cpu.physicalCores));
    addFact(page->facts, i18nc("@label number of them", "Logical processors:"), count(cpu.cores.size()));
    addFact(page->facts,
            i18nc("@label of the processor", "Virtualization:"),
            cpu.virtualization ? i18nc("@item virtualization", "Enabled") : i18nc("@item virtualization", "Disabled"));
    addFact(page->facts, i18nc("@label of the processor", "L1 cache:"), cpu.caches[0] ? Text::size(cpu.caches[0]) : QString());
    addFact(page->facts, i18nc("@label of the processor", "L2 cache:"), cpu.caches[1] ? Text::size(cpu.caches[1]) : QString());
    addFact(page->facts, i18nc("@label of the processor", "L3 cache:"), cpu.caches[2] ? Text::size(cpu.caches[2]) : QString());
    addFact(page->facts, i18nc("@label of the processor", "Temperature:"), degrees(cpu.temperature));
    notify(page);
}

void Performance::updateMemory(const MemorySample &memory)
{
    Resource *page = resource(Resource::Memory, u"memory"_s);
    if (page->graphs.isEmpty()) {
        page->title = i18nc("@title", "Memory");
        addGraph(page, page->graphs, i18nc("@label of a graph", "Memory usage"));
    }
    const double total = std::max<qint64>(1, memory.total);
    const double used = memory.used() / total;
    page->graphs[0]->ceiling = Text::size(memory.total);
    page->graphs[0]->add(used);
    page->thumbnail->add(used);
    page->model = Text::size(memory.installed > 0 ? memory.installed : memory.total);
    page->summary = {i18nc("@info memory in use, whole memory and percentage",
                           "%1/%2 GB (%3)",
                           QLocale().toString(double(memory.used()) / (1LL << 30), 'f', 1),
                           QLocale().toString(double(memory.total) / (1LL << 30), 'f', 1),
                           Text::percent(used))};

    const auto part = [total](const QString &label, qint64 bytes, const QString &explanation) {
        return QVariantMap{{u"label"_s, label}, {u"value"_s, Text::size(bytes)}, {u"fraction"_s, bytes / total}, {u"explanation"_s, explanation}};
    };
    const qint64 standby = std::max<qint64>(0, memory.available - memory.free - memory.modified);
    page->parts = {
        part(i18nc("@label of memory", "In use"), memory.used(), i18nc("@info:tooltip", "Used by processes, drivers or the system")),
        part(i18nc("@label of memory", "Modified"),
             memory.modified,
             i18nc("@info:tooltip", "Has to be written to disk before it can be used for something else")),
        part(i18nc("@label of memory", "Standby"), standby, i18nc("@info:tooltip", "Holds files in case they are needed again; it can be used at any moment")),
        part(i18nc("@label of memory", "Free"), memory.free, i18nc("@info:tooltip", "Not used for anything")),
    };
    page->figures = {
        entry(i18nc("@label of memory", "In use (Compressed)"),
              i18nc("@item memory in use and how much of it is compressed", "%1 (%2)", Text::size(memory.used()), Text::size(memory.compressed))),
        entry(i18nc("@label of memory", "Available"), Text::size(memory.available)),
        entry(i18nc("@label of memory", "Committed"), Text::size(memory.committed)),
        entry(i18nc("@label of memory", "Cached"), Text::size(memory.cached)),
        entry(i18nc("@label of the memory of the kernel", "Reclaimable kernel"), Text::size(memory.reclaimableKernel)),
        entry(i18nc("@label of the memory of the kernel", "Fixed kernel"), Text::size(memory.fixedKernel)),
    };
    page->facts.clear();
    addFact(page->facts, i18nc("@label of memory", "Type:"), memory.type);
    addFact(page->facts,
            i18nc("@label of memory", "Speed:"),
            memory.speed > 0 ? i18nc("@item megatransfers per second", "%1 MT/s", count(memory.speed)) : QString());
    addFact(page->facts,
            i18nc("@label of memory", "Slots used:"),
            memory.usedBanks > 0 && memory.banks > 0 ? i18nc("@item slots of memory", "%1 of %2", memory.usedBanks, memory.banks) : QString());
    addFact(page->facts, i18nc("@label of memory", "Form factor:"), memory.formFactor);
    addFact(page->facts,
            i18nc("@label of memory", "Hardware reserved:"),
            memory.installed > memory.total ? Text::size(memory.installed - memory.total, 0) : QString());
    notify(page);
}

void Performance::updateDisk(const DiskSample &disk, int number)
{
    Resource *page = resource(Resource::Disk, u"disk:"_s + disk.device);
    if (page->graphs.isEmpty()) {
        addGraph(page, page->graphs, i18nc("@label of a graph", "Active time"))->ceiling = Text::percent(1);
        addGraph(page, page->graphs, i18nc("@label of a graph", "Disk transfer rate"), true)->secondDashed = true;
    }
    // The place where it can be found, as Windows does with the letter.
    page->title = disk.places.isEmpty() ? i18nc("@title number of a disk", "Disk %1", number)
                                        : i18nc("@title number of a disk and where it is mounted",
                                                "Disk %1 (%2)",
                                                number,
                                                disk.places.first(std::min<qsizetype>(2, disk.places.size())).join(u", "_s));
    page->model = disk.model.isEmpty() ? disk.device : disk.model;
    const QString type = disk.kind == DiskSample::Hdd ? i18nc("@item hard drive", "HDD")
        : disk.kind == DiskSample::Ssd                ? i18nc("@item solid state drive", "SSD")
                                                      : i18nc("@item kind of disk", "Removable");
    const QString fullType = i18nc("@item kind of disk and how it is connected", "%1 (%2)", type, disk.transport);
    page->summary = {type, Text::percent(disk.active)};
    page->thumbnail->add(disk.active);
    page->graphs[0]->add(disk.active);
    History *transfer = page->graphs[1];
    transfer->add(disk.read, disk.write);
    transfer->maximum = roundUp(highest(*transfer), 100 * 1024);
    transfer->ceiling = Text::rate(transfer->maximum);

    QVariantMap read = entry(i18nc("@label of a disk", "Read speed"), Text::rate(disk.read));
    QVariantMap write = entry(i18nc("@label of a disk", "Write speed"), Text::rate(disk.write));
    read[u"line"_s] = u"solid"_s;
    write[u"line"_s] = u"dashed"_s;
    page->figures = {
        entry(i18nc("@label of a disk", "Active time"), Text::percent(disk.active)),
        entry(i18nc("@label of a disk", "Average response time"),
              i18nc("@item milliseconds", "%1 ms", QLocale().toString(disk.response, 'f', disk.response > 0 && disk.response < 100 ? 1 : 0))),
        read,
        write,
    };
    page->facts.clear();
    addFact(page->facts, i18nc("@label of a disk", "Capacity:"), Text::size(disk.capacity, 0));
    addFact(page->facts, i18nc("@label of a disk", "Formatted:"), Text::size(disk.formatted, 0));
    addFact(page->facts, i18nc("@label of a disk", "System disk:"), yesOrNo(disk.system));
    addFact(page->facts, i18nc("@label of a disk", "Swap space:"), yesOrNo(disk.swap));
    addFact(page->facts, i18nc("@label of a disk", "Type:"), fullType);
    addFact(page->facts, i18nc("@label of a disk", "Temperature:"), degrees(disk.temperature));
    if (const auto health = m_health.constFind(disk.device); health != m_health.cend()) {
        addFact(page->facts,
                i18nc("@label of a disk", "Health:"),
                *health == DiskHealth::Good           ? i18nc("@item health of a disk", "Good")
                    : *health == DiskHealth::Unstable ? i18nc("@item health of a disk", "Shows signs of wear")
                                                      : i18nc("@item health of a disk", "Failing: make a copy of your files"));
    }
    notify(page);
}

void Performance::setHealth(const QHash<QString, DiskHealth::State> &disks)
{
    m_health = disks;
}

void Performance::updateNetwork(const NetworkSample &network)
{
    Resource *page = resource(Resource::Network, u"network:"_s + network.device);
    if (page->graphs.isEmpty()) {
        History *graph = addGraph(page, page->graphs, i18nc("@label of a graph", "Throughput"), true);
        graph->secondDashed = true;
        page->thumbnail->hasSecond = true;
        page->thumbnail->secondDashed = true;
    }
    const QString kind = network.kind == NetworkSample::Wifi ? i18nc("@item kind of network", "Wi-Fi")
        : network.kind == NetworkSample::Vpn                 ? i18nc("@item kind of network", "VPN")
                                                             : i18nc("@item kind of network", "Ethernet");
    page->title = kind;
    page->model = network.adapter.isEmpty() ? network.device : network.adapter;
    const auto [sent, received] = Text::bitRates(network.sent, network.received);
    page->summary = {network.ssid.isEmpty() ? network.device : network.ssid, i18nc("@info what is sent and received", "S: %1 R: %2", sent, received)};
    History *graph = page->graphs[0];
    graph->add(network.received, network.sent);
    graph->maximum = roundUp(highest(*graph), 100e3 / 8);
    graph->ceiling = Text::bitRate(graph->maximum);
    page->thumbnail->add(network.received, network.sent);
    page->thumbnail->maximum = graph->maximum;

    QVariantMap sending = entry(i18nc("@label of a network", "Send"), Text::bitRate(network.sent));
    QVariantMap receiving = entry(i18nc("@label of a network", "Receive"), Text::bitRate(network.received));
    sending[u"line"_s] = u"dashed"_s;
    receiving[u"line"_s] = u"solid"_s;
    page->figures = {sending, receiving};
    page->facts.clear();
    addFact(page->facts, i18nc("@label of a network", "Adapter name:"), network.device);
    addFact(page->facts, i18nc("@label of a Wi-Fi network", "SSID:"), network.ssid);
    addFact(page->facts, i18nc("@label of a network", "Connection type:"), kind);
    addFact(page->facts, i18nc("@label of a network", "Link speed:"), network.speed > 0 ? Text::bitRate(network.speed / 8) : QString());
    addFact(page->facts, i18nc("@label of a network", "IPv4 address:"), network.ipv4);
    addFact(page->facts, i18nc("@label of a network", "IPv6 address:"), network.ipv6);
    addFact(page->facts, i18nc("@label of a Wi-Fi network", "Signal strength:"), network.signal >= 0 ? Text::percent(network.signal / 100.0) : QString());
    notify(page);
}

void Performance::updateGpu(const GpuSample &gpu, int number)
{
    Resource *page = resource(Resource::Gpu, u"gpu:"_s + gpu.location);
    if (page->graphs.isEmpty()) {
        addGraph(page, page->cells, i18nc("@item part of a graphics card", "3D"));
        addGraph(page, page->cells, i18nc("@item part of a graphics card", "Memory bus"));
        addGraph(page, page->cells, i18nc("@item part of a graphics card", "Video encode"));
        addGraph(page, page->cells, i18nc("@item part of a graphics card", "Video decode"));
        addGraph(page, page->graphs, i18nc("@label of a graph", "Dedicated GPU memory usage"));
    }
    page->title = i18nc("@title number of a graphics card", "GPU %1", number);
    page->model = gpu.name;
    const QString load = Text::percent(gpu.load());
    page->summary = {gpu.name,
                     gpu.asleep                ? i18nc("@info graphics card that is turned off to save power", "Suspended")
                         : gpu.temperature > 0 ? i18nc("@info load and temperature", "%1 (%2)", load, degrees(gpu.temperature))
                                               : load};
    page->thumbnail->add(gpu.load());
    for (int i = 0; i < GpuSample::EngineCount; ++i) {
        page->cells[i]->add(gpu.engines[i]);
        page->cells[i]->current = Text::percent(gpu.engines[i]);
    }
    page->graphs[0]->add(gpu.memory > 0 ? double(gpu.usedMemory) / gpu.memory : 0);
    page->graphs[0]->ceiling = Text::size(gpu.memory);

    page->figures = {
        entry(i18nc("@label of a graphics card", "Utilization"), load),
        entry(i18nc("@label of a graphics card", "Dedicated GPU memory"),
              i18nc("@item memory, how much of the whole",
                    "%1/%2 GB",
                    QLocale().toString(double(gpu.usedMemory) / (1LL << 30), 'f', 1),
                    QLocale().toString(double(gpu.memory) / (1LL << 30), 'f', 1))),
    };
    if (gpu.temperature > 0) {
        page->figures << entry(i18nc("@label of a graphics card", "GPU temperature"), degrees(gpu.temperature));
    }
    if (gpu.power > 0) {
        page->figures << entry(i18nc("@label of a graphics card", "Power"), i18nc("@item watts", "%1 W", QLocale().toString(gpu.power, 'f', 0)));
    }
    page->facts.clear();
    addFact(page->facts, i18nc("@label of a graphics card", "Driver version:"), gpu.driver);
    addFact(page->facts, i18nc("@label of a graphics card", "Physical location:"), i18nc("@item place of a card", "PCI bus %1", gpu.location));
    notify(page);
}
