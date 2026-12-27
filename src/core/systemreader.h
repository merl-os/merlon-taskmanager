#pragma once

#include "keptfile.h"
#include "snapshot.h"

#include <unordered_map>
#include <vector>

/** Reads processor, memory, disks and network adapters from /proc and /sys. */
class SystemReader
{
public:
    explicit SystemReader(const QString &proc = QStringLiteral("/proc"), const QString &sys = QStringLiteral("/sys"));

    int cores() const;
    /**
     * Fills in everything but processes and GPUs. If the snapshot is brief, also without what does
     * not go in a graph.
     * @param elapsed seconds since the last call
     */
    void read(Snapshot &snapshot, double elapsed);

    /**
     * The units of the processes of the snapshot. What they read from and wrote to disk is only
     * looked at where that of some process is not known: anyone can read the file of a control group,
     * unlike that of each process.
     */
    void readUnits(Snapshot &snapshot, double elapsed);
    /** Gives back what the files that stay open take, if nothing is going to be read for a while. */
    void closeFiles();

private:
    struct CpuTimes {
        quint64 total = 0;
        quint64 idle = 0;
        quint64 kernel = 0;
    };
    struct DiskCounters {
        quint64 operations = 0;
        quint64 waited = 0; ///< ms
        quint64 active = 0; ///< ms
        quint64 read = 0;
        quint64 written = 0;
    };
    struct NetworkCounters {
        quint64 received = 0;
        quint64 sent = 0;
    };
    struct Unit {
        KeptFile weight;
        KeptFile idle;
        KeptFile freeze;
        std::optional<quint64> bytes;
        quint64 round = 0;
    };

    void probeCpu();
    void probeMemory();
    void probeDisks();
    void probeNetworks();
    void readCpu(CpuSample &cpu, bool brief);
    void readMemory(MemorySample &memory);
    void readDisks(QList<DiskSample> &disks, double elapsed);
    void readNetworks(QList<NetworkSample> &networks, double elapsed);
    QStringList physicalDisks(const QString &device) const;

    QString m_proc;
    QString m_sys;
    int m_untilProbe = 0; ///< readings left
    bool m_brief = false; ///< so was the last one
    // What seldom changes is looked at from time to time.
    CpuSample m_cpu;
    MemorySample m_memory;
    QList<DiskSample> m_disks;
    QList<NetworkSample> m_networks;
    QString m_cpuTemperature;
    struct Frequency {
        QByteArray path;
        KeptFile file;
    };
    std::vector<Frequency> m_frequencies; ///< one of each processor

    QList<CpuTimes> m_cpuTimes;
    QHash<QString, DiskCounters> m_diskCounters;
    QHash<QString, NetworkCounters> m_networkCounters;
    std::unordered_map<QString, Unit> m_units;
    quint64 m_unitRound = 0;
};
