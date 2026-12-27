#include "systemreader.h"

#include "controlgroup.h"
#include "files.h"
#include "hardwarenames.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QNetworkInterface>
#include <QSet>

#include <utility>

using namespace Qt::StringLiterals;

namespace
{
/** Readings between two looks at what seldom changes, and with the window out of the screen. */
constexpr int s_probeEvery = 5;
constexpr int s_probeEveryBrief = 60;

QStringList folders(const QString &path, const QStringList &names = {})
{
    return QDir(path).entryList(names, QDir::Dirs | QDir::NoDotAndDotDot);
}

double rate(quint64 now, quint64 before, double elapsed)
{
    return elapsed > 0 && now > before ? (now - before) / elapsed : 0;
}

/** "48K" */
qint64 cacheSize(const QString &text)
{
    const qint64 number = QStringView(text).chopped(text.isEmpty() ? 0 : 1).toLongLong();
    return text.endsWith(u'M') ? number << 20 : text.endsWith(u'K') ? number << 10 : text.toLongLong();
}

/** Path of the first temperature in one of these folders. */
QString firstTemperature(const QString &parent)
{
    for (const QString &folder : folders(parent, {u"hwmon*"_s})) {
        const QString inside = parent + u'/' + folder;
        if (QFile::exists(inside + "/temp1_input"_L1)) {
            return inside + "/temp1_input"_L1;
        }
        const QString deeper = folder == "hwmon"_L1 ? firstTemperature(inside) : QString();
        if (!deeper.isEmpty()) {
            return deeper;
        }
    }
    return {};
}

double temperature(const QString &path)
{
    return path.isEmpty() ? 0 : Files::number(path) / 1000.0;
}

/** The parts of the system: a disk that holds them is better known as "/". */
bool isSystemPlace(const QString &place)
{
    static const QStringList known{u"/"_s, u"/sysroot"_s, u"/boot"_s, u"/boot/efi"_s, u"/efi"_s, u"/etc"_s, u"/usr"_s, u"/home"_s, u"/var"_s};
    return known.contains(place) || place.startsWith("/var/"_L1) || place.startsWith("/sysroot/"_L1);
}
}

SystemReader::SystemReader(const QString &proc, const QString &sys)
    : m_proc(proc)
    , m_sys(sys)
{
    probeCpu();
    probeMemory();
}

int SystemReader::cores() const
{
    return std::max<int>(1, m_cpu.cores.size());
}

void SystemReader::read(Snapshot &snapshot, double elapsed)
{
    const bool back = std::exchange(m_brief, snapshot.brief) && !snapshot.brief;
    if (--m_untilProbe < 0 || back) {
        m_untilProbe = (snapshot.brief ? s_probeEveryBrief : s_probeEvery) - 1;
        probeDisks();
        probeNetworks();
    }
    readCpu(snapshot.cpu, snapshot.brief);
    readMemory(snapshot.memory);
    readDisks(snapshot.disks, elapsed);
    readNetworks(snapshot.networks, elapsed);
}

void SystemReader::probeCpu()
{
    const QByteArray info = Files::read(m_proc + "/cpuinfo"_L1);
    QSet<QByteArray> cores;
    QSet<QByteArray> sockets;
    QByteArray socket;
    int logical = 0;
    for (const QByteArray &line : info.split('\n')) {
        const qsizetype colon = line.indexOf(':');
        if (colon < 0) {
            continue;
        }
        const QByteArray key = line.first(colon).trimmed();
        const QByteArray value = line.sliced(colon + 1).trimmed();
        if (key == "processor") {
            ++logical;
        } else if (key == "model name" && m_cpu.model.isEmpty()) {
            m_cpu.model = QString::fromUtf8(value);
        } else if (key == "physical id") {
            socket = value;
            sockets.insert(value);
        } else if (key == "core id") {
            cores.insert(socket + ':' + value);
        } else if (key == "flags" && !m_cpu.virtualization) {
            const QList<QByteArray> flags = value.split(' ');
            m_cpu.virtualization = flags.contains("svm") || flags.contains("vmx");
        }
    }
    m_cpu.cores.resize(logical);
    m_cpu.sockets = std::max<int>(1, sockets.size());
    m_cpu.physicalCores = cores.isEmpty() ? logical : cores.size();

    const QString cpus = m_sys + "/devices/system/cpu"_L1;
    QSet<QString> counted;
    for (const QString &cpu : folders(cpus, {u"cpu[0-9]*"_s})) {
        const QString frequency = cpus + u'/' + cpu + "/cpufreq/scaling_cur_freq"_L1;
        if (QFile::exists(frequency)) {
            m_frequencies.push_back({QFile::encodeName(frequency), {}});
        }
        for (const QString &index : folders(cpus + u'/' + cpu + "/cache"_L1, {u"index*"_s})) {
            const QString cache = cpus + u'/' + cpu + "/cache/"_L1 + index;
            const int level = Files::number(cache + "/level"_L1);
            // Each cache shows up in every core that shares it.
            const QString id = index + u' ' + Files::line(cache + "/shared_cpu_list"_L1);
            if (level >= 1 && level <= 3 && !counted.contains(id)) {
                counted.insert(id);
                m_cpu.caches[level - 1] += cacheSize(Files::line(cache + "/size"_L1));
            }
        }
    }
    // In MHz and, that of Intel, in kHz.
    m_cpu.baseFrequency = Files::number(cpus + "/cpu0/acpi_cppc/nominal_freq"_L1) * 1e6;
    if (const qint64 base = Files::number(cpus + "/cpu0/cpufreq/base_frequency"_L1); base > 0) {
        m_cpu.baseFrequency = base * 1e3;
    }

    const QString monitors = m_sys + "/class/hwmon"_L1;
    for (const QString &monitor : folders(monitors)) {
        static const QStringList known{u"k10temp"_s, u"zenpower"_s, u"coretemp"_s, u"cpu_thermal"_s};
        if (known.contains(Files::line(monitors + u'/' + monitor + "/name"_L1))) {
            m_cpuTemperature = monitors + u'/' + monitor + "/temp1_input"_L1;
            break;
        }
    }
}

void SystemReader::readCpu(CpuSample &cpu, bool brief)
{
    cpu = m_cpu;
    QList<CpuTimes> times;
    for (const QByteArray &line : Files::read(m_proc + "/stat"_L1).split('\n')) {
        if (!line.startsWith("cpu")) {
            break;
        }
        // user nice system idle iowait irq softirq steal; what follows is already in user.
        const QList<QByteArray> fields = line.simplified().split(' ');
        CpuTimes now;
        for (int i = 1; i <= 8 && i < fields.size(); ++i) {
            const quint64 value = fields[i].toULongLong();
            now.total += value;
            now.idle += i == 4 || i == 5 ? value : 0;
            now.kernel += i == 3 || i == 6 || i == 7 ? value : 0;
        }
        times.append(now);
    }
    const auto load = [&](qsizetype i) {
        CpuSample::Load result;
        if (i < times.size() && i < m_cpuTimes.size() && times[i].total > m_cpuTimes[i].total) {
            const double total = times[i].total - m_cpuTimes[i].total;
            const double idle = times[i].idle > m_cpuTimes[i].idle ? times[i].idle - m_cpuTimes[i].idle : 0;
            const double kernel = times[i].kernel > m_cpuTimes[i].kernel ? times[i].kernel - m_cpuTimes[i].kernel : 0;
            result.total = std::clamp(1 - idle / total, 0.0, 1.0);
            result.kernel = std::clamp(kernel / total, 0.0, 1.0);
        }
        return result;
    };
    cpu.load = load(0);
    cpu.cores.resize(std::max<qsizetype>(0, times.size() - 1));
    for (qsizetype i = 0; i < cpu.cores.size(); ++i) {
        cpu.cores[i] = load(i + 1);
    }
    m_cpuTimes = times;

    if (brief) {
        return; // the rest is not in the graphs, and stays as it was
    }
    double sum = 0;
    char buffer[64];
    for (Frequency &frequency : m_frequencies) {
        sum += frequency.file.read(frequency.path.constData(), buffer).trimmed().toLongLong() * 1e3;
    }
    m_cpu.frequency = cpu.frequency = m_frequencies.empty() ? 0 : sum / m_frequencies.size();
    m_cpu.temperature = cpu.temperature = temperature(m_cpuTemperature);
    m_cpu.handles = cpu.handles = Files::read(m_proc + "/sys/fs/file-nr"_L1).simplified().split(' ').first().toLongLong();
    m_cpu.uptime = cpu.uptime = qint64(Files::read(m_proc + "/uptime"_L1).split(' ').first().toDouble());
}

void SystemReader::probeMemory()
{
    if (m_sys == "/sys"_L1) {
        HardwareNames::describeMemory(m_memory);
    }
}

void SystemReader::readMemory(MemorySample &memory)
{
    memory = m_memory;
    QHash<QByteArray, qint64> values;
    for (const QByteArray &line : Files::read(m_proc + "/meminfo"_L1).split('\n')) {
        const qsizetype colon = line.indexOf(':');
        if (colon > 0) {
            values.insert(line.first(colon), line.sliced(colon + 1).simplified().split(' ').first().toLongLong() * 1024);
        }
    }
    memory.total = values.value("MemTotal");
    memory.available = values.value("MemAvailable");
    memory.free = values.value("MemFree");
    memory.modified = values.value("Dirty") + values.value("Writeback");
    memory.cached = values.value("Cached") + values.value("Buffers") + values.value("SReclaimable");
    memory.committed = values.value("Committed_AS");
    memory.reclaimableKernel = values.value("KReclaimable", values.value("SReclaimable"));
    memory.fixedKernel = values.value("SUnreclaim");
    memory.compressed = values.value("Zswap");
    for (const QString &device : folders(m_sys + "/block"_L1, {u"zram*"_s})) {
        const QList<QByteArray> fields = Files::read(m_sys + "/block/"_L1 + device + "/mm_stat"_L1).simplified().split(' ');
        memory.compressed += fields.size() > 2 ? fields[2].toLongLong() : 0;
    }
}

QStringList SystemReader::physicalDisks(const QString &device) const
{
    // Encrypted disks and volumes are made of others.
    const QStringList parts = folders(m_sys + "/class/block/"_L1 + device + "/slaves"_L1);
    if (!parts.isEmpty()) {
        QStringList result;
        for (const QString &part : parts) {
            result << physicalDisks(part);
        }
        return result;
    }
    if (QFile::exists(m_sys + "/block/"_L1 + device)) {
        return {device};
    }
    for (const DiskSample &disk : m_disks) {
        if (QFile::exists(m_sys + "/block/"_L1 + disk.device + u'/' + device)) {
            return {disk.device};
        }
    }
    return {};
}

void SystemReader::probeDisks()
{
    m_disks.clear();
    const QString blocks = m_sys + "/block"_L1;
    for (const QString &device : folders(blocks)) {
        const QString folder = blocks + u'/' + device;
        // Without hardware behind: loops, compressed memory, volumes… And optical drives.
        if (!QFile::exists(folder + "/device"_L1) || device.startsWith("sr"_L1) || Files::number(folder + "/size"_L1) == 0) {
            continue;
        }
        DiskSample disk;
        disk.device = device;
        disk.model = Files::line(folder + "/device/model"_L1);
        disk.capacity = Files::number(folder + "/size"_L1) * 512;
        const bool usb = QFileInfo(folder).canonicalFilePath().contains("/usb"_L1);
        disk.transport = device.startsWith("nvme"_L1) ? u"NVMe"_s : usb ? u"USB"_s : device.startsWith("mmc"_L1) ? u"SD"_s : u"SATA"_s;
        disk.kind = Files::number(folder + "/removable"_L1)  ? DiskSample::Removable
            : Files::number(folder + "/queue/rotational"_L1) ? DiskSample::Hdd
                                                             : DiskSample::Ssd;
        for (const QString &partition : folders(folder, {device + u'*'})) {
            disk.formatted += Files::number(folder + u'/' + partition + "/size"_L1) * 512;
        }
        if (m_sys == "/sys"_L1) {
            HardwareNames::describeDisk(disk);
        }
        // Here and not each time: the disk has to be asked, and it takes its time to answer.
        disk.temperature = temperature(firstTemperature(folder + "/device"_L1));
        m_disks.append(disk);
    }

    const auto find = [this](const QString &device) {
        QList<DiskSample *> result;
        const QStringList names = physicalDisks(device);
        for (DiskSample &disk : m_disks) {
            if (names.contains(disk.device)) {
                result << &disk;
            }
        }
        return result;
    };
    const auto deviceName = [](const QString &path) {
        const QString real = QFileInfo(path).canonicalFilePath();
        return (real.isEmpty() ? path : real).section(u'/', -1);
    };
    QMap<QString, QStringList> places;
    // id parent major:minor root place options … - type source options
    for (const QByteArray &line : Files::read(m_proc + "/self/mountinfo"_L1).split('\n')) {
        const qsizetype dash = line.indexOf(" - ");
        const QList<QByteArray> before = line.first(std::max<qsizetype>(0, dash)).split(' ');
        const QList<QByteArray> after = line.sliced(dash + 3 > line.size() || dash < 0 ? line.size() : dash + 3).split(' ');
        if (before.size() < 5 || after.size() < 2 || !after[1].startsWith("/dev/")) {
            continue;
        }
        QByteArray place = before[4];
        place.replace("\\040", " ");
        places[deviceName(QString::fromUtf8(after[1]))] << QString::fromUtf8(place);
    }
    for (auto it = places.cbegin(); it != places.cend(); ++it) {
        for (DiskSample *disk : find(it.key())) {
            for (const QString &place : it.value()) {
                // In an image-based system the root is not on a disk, but /sysroot is.
                disk->system |= place == "/"_L1 || place == "/sysroot"_L1;
                const QString name = place.section(u'/', -1);
                if (!isSystemPlace(place) && !disk->places.contains(name)) {
                    disk->places << name;
                }
            }
        }
    }
    for (DiskSample &disk : m_disks) {
        if (disk.system) {
            disk.places.prepend(u"/"_s);
        }
    }
    for (const QByteArray &line : Files::read(m_proc + "/swaps"_L1).split('\n').sliced(1)) {
        const QList<QByteArray> fields = line.simplified().split(' ');
        for (DiskSample *disk : fields.size() > 1 && fields[1] == "partition" ? find(deviceName(QString::fromUtf8(fields[0]))) : QList<DiskSample *>()) {
            disk->swap = true;
        }
        for (DiskSample &disk : m_disks) {
            disk.swap |= disk.system && fields.size() > 1 && fields[1] == "file";
        }
    }
}

void SystemReader::readDisks(QList<DiskSample> &disks, double elapsed)
{
    disks = m_disks;
    QHash<QString, DiskCounters> counters;
    for (DiskSample &disk : disks) {
        const QList<QByteArray> fields = Files::read(m_sys + "/block/"_L1 + disk.device + "/stat"_L1).simplified().split(' ');
        if (fields.size() < 10) {
            continue;
        }
        const auto field = [&fields](int i) {
            return fields[i].toULongLong();
        };
        const DiskCounters now{field(0) + field(4), field(3) + field(7), field(9), field(2) * 512, field(6) * 512};
        counters.insert(disk.device, now);
        if (const auto before = m_diskCounters.constFind(disk.device); before != m_diskCounters.cend()) {
            disk.active = std::min(1.0, rate(now.active, before->active, elapsed) / 1000);
            disk.read = rate(now.read, before->read, elapsed);
            disk.write = rate(now.written, before->written, elapsed);
            disk.response = now.operations > before->operations ? rate(now.waited, before->waited, now.operations - before->operations) : 0;
        }
    }
    m_diskCounters = counters;
}

void SystemReader::probeNetworks()
{
    m_networks.clear();
    const QString root = m_sys + "/class/net"_L1;
    for (const QString &device : folders(root)) {
        const QString folder = root + u'/' + device;
        const bool hardware = QFile::exists(folder + "/device"_L1);
        // Those of virtual machines are also of this kind, but they are part of a bridge.
        const bool vpn = !hardware && !QFile::exists(folder + "/master"_L1)
            && (QFile::exists(folder + "/tun_flags"_L1) || Files::read(folder + "/uevent"_L1).contains("DEVTYPE=wireguard"));
        const QString state = Files::line(folder + "/operstate"_L1);
        if (!(hardware && state == "up"_L1) && !(vpn && state != "down"_L1)) {
            continue;
        }
        NetworkSample network;
        network.device = device;
        network.kind = vpn                                                                     ? NetworkSample::Vpn
            : QFile::exists(folder + "/wireless"_L1) || QFile::exists(folder + "/phy80211"_L1) ? NetworkSample::Wifi
                                                                                               : NetworkSample::Ethernet;
        network.speed = std::max(0LL, Files::number(folder + "/speed"_L1)) * 1e6;
        if (m_sys == "/sys"_L1) {
            HardwareNames::describeNetwork(network);
            for (const QNetworkAddressEntry &entry : QNetworkInterface::interfaceFromName(device).addressEntries()) {
                const QHostAddress address = entry.ip();
                if (address.protocol() == QAbstractSocket::IPv4Protocol && network.ipv4.isEmpty()) {
                    network.ipv4 = address.toString();
                } else if (address.protocol() == QAbstractSocket::IPv6Protocol && (network.ipv6.isEmpty() || address.isLinkLocal())) {
                    // The local one, as in Windows; it comes with the name of the adapter.
                    network.ipv6 = address.toString().section(u'%', 0, 0);
                }
            }
        }
        m_networks.append(network);
    }
}

void SystemReader::readNetworks(QList<NetworkSample> &networks, double elapsed)
{
    networks = m_networks;
    QHash<QString, NetworkCounters> counters;
    for (NetworkSample &network : networks) {
        const QString statistics = m_sys + "/class/net/"_L1 + network.device + "/statistics/"_L1;
        const NetworkCounters now{quint64(Files::number(statistics + "rx_bytes"_L1)), quint64(Files::number(statistics + "tx_bytes"_L1))};
        counters.insert(network.device, now);
        if (const auto before = m_networkCounters.constFind(network.device); before != m_networkCounters.cend()) {
            network.received = rate(now.received, before->received, elapsed);
            network.sent = rate(now.sent, before->sent, elapsed);
        }
    }
    m_networkCounters = counters;
}

void SystemReader::closeFiles()
{
    for (auto &[path, unit] : m_units) {
        unit.weight.close();
        unit.idle.close();
        unit.freeze.close();
    }
    for (Frequency &frequency : m_frequencies) {
        frequency.file.close();
    }
}

void SystemReader::readUnits(Snapshot &snapshot, double elapsed)
{
    QHash<QString, bool> groups; // whether there is some process whose use of the disks is not known
    for (const ProcessSample &process : std::as_const(snapshot.processes)) {
        if (!process.cgroup.isEmpty()) {
            groups[process.cgroup] |= !process.disk;
        }
    }
    // An application is a single row, whatever the units it has: with one it needs all of them.
    QHash<QString, QString> applications; // by path of the unit
    QSet<QString> unknown;
    for (const auto &[path, incomplete] : std::as_const(groups).asKeyValueRange()) {
        const ControlGroup group = ControlGroup::parse(path);
        if (group.path.isEmpty()) {
            continue;
        }
        applications.insert(group.path, group.application.isEmpty() ? group.path : group.application);
        if (incomplete) {
            unknown.insert(applications.value(group.path));
        }
    }

    QSet<QByteArray> numbers;
    for (const DiskSample &disk : std::as_const(m_disks)) {
        numbers.insert(Files::read(m_sys + "/block/"_L1 + disk.device + "/dev"_L1).trimmed());
    }
    ++m_unitRound;
    char buffer[64];
    for (const auto &[path, application] : std::as_const(applications).asKeyValueRange()) {
        const QString folder = m_sys + "/fs/cgroup"_L1 + path;
        const QByteArray weight = QFile::encodeName(folder + "/cpu.weight"_L1);
        const QByteArray freeze = QFile::encodeName(folder + "/cgroup.freeze"_L1);
        Unit &known = m_units[path];
        known.round = m_unitRound;
        UnitSample unit;
        if (const int value = known.weight.read(weight.constData(), buffer).trimmed().toInt(); value > 0) {
            unit.weight = value;
        }
        // What only has what is left says that it weighs 1, which is also possible without that.
        if (unit.weight == 1) {
            const QByteArray idle = QFile::encodeName(folder + "/cpu.idle"_L1);
            unit.weight = known.idle.read(idle.constData(), buffer).trimmed() == "1" ? 0 : 1;
        }
        unit.frozen = known.freeze.read(freeze.constData(), buffer).trimmed() == "1";
        std::optional<quint64> bytes;
        if (unknown.contains(application) && QFile::exists(folder + "/io.stat"_L1)) {
            bytes = 0;
            // 259:3 rbytes=1 wbytes=2 rios=… Also has compressed memory, which is not a disk.
            for (const QByteArray &line : Files::read(folder + "/io.stat"_L1).split('\n')) {
                const QList<QByteArray> fields = line.split(' ');
                for (const QByteArray &field : numbers.contains(fields.first()) ? fields.sliced(1) : QList<QByteArray>()) {
                    if (field.startsWith("rbytes=") || field.startsWith("wbytes=")) {
                        *bytes += field.sliced(7).toULongLong();
                    }
                }
            }
            unit.disk = known.bytes ? rate(*bytes, *known.bytes, elapsed) : 0;
        }
        known.bytes = bytes;
        snapshot.units.insert(path, unit);
    }
    std::erase_if(m_units, [this](const auto &entry) {
        return entry.second.round != m_unitRound;
    });
}
