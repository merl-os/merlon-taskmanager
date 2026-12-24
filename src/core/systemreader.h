#pragma once

#include "snapshot.h"

/** Reads processor, memory, disks and network adapters from /proc and /sys. */
class SystemReader
{
public:
    explicit SystemReader(const QString &proc = QStringLiteral("/proc"), const QString &sys = QStringLiteral("/sys"));

    int cores() const;
    /** @param elapsed seconds since the last call; it fills in everything but processes and GPUs */
    void read(Snapshot &snapshot, double elapsed);

    /**
     * Bytes that the processes of each control group read from and wrote to disk. Its file can
     * be read by anyone, unlike that of each process.
     */
    void readUnits(Snapshot &snapshot, const QStringList &paths, double elapsed);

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

    void probeCpu();
    void probeMemory();
    void probeDisks();
    void probeNetworks();
    void readCpu(CpuSample &cpu);
    void readMemory(MemorySample &memory);
    void readDisks(QList<DiskSample> &disks, double elapsed);
    void readNetworks(QList<NetworkSample> &networks, double elapsed);
    QStringList physicalDisks(const QString &device) const;

    QString m_proc;
    QString m_sys;
    int m_readings = 0;
    // What seldom changes is looked at from time to time.
    CpuSample m_cpu;
    MemorySample m_memory;
    QList<DiskSample> m_disks;
    QList<NetworkSample> m_networks;
    QString m_cpuTemperature;
    QHash<QString, QString> m_diskTemperature;
    QStringList m_frequencies;

    QList<CpuTimes> m_cpuTimes;
    QHash<QString, DiskCounters> m_diskCounters;
    QHash<QString, NetworkCounters> m_networkCounters;
    QHash<QString, quint64> m_unitBytes;
};
