#pragma once

#include <QHash>
#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <memory>
#include <optional>

/** What one process was doing during the last interval. Rates are per second. */
struct ProcessSample {
    enum Architecture {
        Unknown,
        X64,
        X86,
        Arm64,
        Arm,
        Other,
    };
    qint64 pid = 0;
    qint64 parent = 0;
    uint uid = 0;
    /** Together with the pid it identifies a process: the system reuses pids. */
    quint64 startTime = 0;
    QString name;
    QString command;
    QString executable; ///< empty if the system does not let us know
    QString cgroup;
    Architecture architecture = Unknown;
    int session = -1; ///< the one it was started in, -1 if none
    bool kernel = false;
    bool stopped = false;
    bool realTime = false; ///< goes before all the others, whatever its niceness is
    int niceness = 0;
    int threads = 0;
    qint64 handles = 0;
    qint64 cpuTime = 0; ///< ms since it started
    qint64 memory = 0; ///< bytes that are not shared with others
    qint64 sharedMemory = 0;
    qint64 committed = 0; ///< bytes it has asked for, whether it uses them or not
    qint64 pageFaults = 0;
    qint64 newPageFaults = 0; ///< since the previous reading
    // What it has read and written since it started, on disks and anything else.
    qint64 reads = 0;
    qint64 writes = 0;
    qint64 readBytes = 0;
    qint64 writtenBytes = 0;
    double cpu = 0; ///< from 0 to 1, 1 being every core
    std::optional<double> disk; ///< bytes; unknown for other users' processes
    double network = 0; ///< bytes
    qint64 networkBytes = 0; ///< since the previous reading, and not each second
    double gpu = 0; ///< from 0 to 1, of the busiest engine
    qint64 gpuMemory = 0;
    int gpuIndex = -1;
    int gpuEngine = -1; ///< GpuSample::Engine
};

/** What systemd's unit was doing, which can also be read for other users' processes. */
struct UnitSample {
    std::optional<double> disk;
    /** Its part of the processor against that of the others: from 1 to 10000, 100 to begin with; 0 to only have what is left. */
    std::optional<int> weight;
    bool frozen = false;
};

struct CpuSample {
    struct Load {
        double total = 0;
        double kernel = 0;
    };
    QString model;
    Load load;
    QList<Load> cores;
    double frequency = 0; ///< Hz
    double baseFrequency = 0; ///< Hz, 0 if unknown
    double temperature = 0; ///< °C, 0 if unknown
    int sockets = 0;
    int physicalCores = 0;
    bool virtualization = false;
    qint64 caches[3] = {};
    int processes = 0;
    int threads = 0;
    qint64 handles = 0;
    qint64 uptime = 0; ///< seconds
};

struct MemorySample {
    qint64 total = 0;
    qint64 available = 0;
    qint64 free = 0;
    qint64 modified = 0;
    qint64 cached = 0;
    qint64 compressed = 0; ///< what zram and zswap take
    qint64 committed = 0;
    qint64 reclaimableKernel = 0;
    qint64 fixedKernel = 0;
    // From the firmware, empty if it does not say.
    QString type;
    QString formFactor;
    int speed = 0; ///< MT/s
    int banks = 0;
    int usedBanks = 0;
    qint64 installed = 0;
    qint64 used() const
    {
        return total - available;
    }
};

struct DiskSample {
    enum Kind {
        Hdd,
        Ssd,
        Removable,
    };
    QString device; ///< such as nvme0n1
    QString model;
    QString transport; ///< NVMe, SATA, USB…
    Kind kind = Ssd;
    QStringList places; ///< where it is mounted, the ones worth showing
    qint64 capacity = 0;
    qint64 formatted = 0;
    bool system = false;
    bool swap = false;
    double active = 0; ///< from 0 to 1
    double response = 0; ///< ms
    double read = 0;
    double write = 0;
    double temperature = 0;
};

struct NetworkSample {
    enum Kind {
        Ethernet,
        Wifi,
        Vpn,
    };
    QString device;
    QString adapter;
    Kind kind = Ethernet;
    QString ssid;
    int signal = -1; ///< percentage, -1 if it does not apply
    QString ipv4;
    QString ipv6;
    double speed = 0; ///< bit/s, 0 if unknown
    double received = 0; ///< bytes
    double sent = 0; ///< bytes
};

struct GpuSample {
    enum Engine {
        Graphics,
        MemoryBus,
        Encoder,
        Decoder,
        EngineCount,
    };
    QString name;
    QString driver;
    QString location; ///< in the PCI bus
    bool asleep = false; ///< reading it would wake it up
    double engines[EngineCount] = {};
    qint64 memory = 0;
    qint64 usedMemory = 0;
    double temperature = 0;
    double power = 0; ///< W
    double load() const
    {
        return std::max({engines[Graphics], engines[Encoder], engines[Decoder]});
    }
};

/** Somebody who has a session open. */
struct UserSample {
    uint uid = 0;
    QString name; ///< the one to log in with
    QString fullName; ///< empty if they did not write it
    QString picture; ///< a file, or empty
    QString session; ///< logind's name for it
    bool connected = true; ///< false if it is still open, but another one is on the screen
    bool operator==(const UserSample &) const = default;
};

struct Snapshot {
    double interval = 0; ///< seconds since the previous one; 0 in the first, which has no rates
    /**
     * Taken while the window is not on screen: only what goes in the graphs and the history. Of the
     * processes there are just those that have used the network, with that and their control group.
     */
    bool brief = false;
    QList<ProcessSample> processes;
    QHash<QString, UnitSample> units; ///< by path of the control group
    CpuSample cpu;
    MemorySample memory;
    QList<DiskSample> disks;
    QList<NetworkSample> networks;
    QList<GpuSample> gpus;
    QList<UserSample> users;
};

using SnapshotPtr = std::shared_ptr<const Snapshot>;
Q_DECLARE_METATYPE(SnapshotPtr)
