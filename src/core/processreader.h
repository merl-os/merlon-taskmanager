#pragma once

#include "keptfile.h"
#include "snapshot.h"

#include <array>
#include <unordered_map>

/** Reads /proc. Rates need two readings, so the first one has none. */
class ProcessReader
{
public:
    explicit ProcessReader(const QString &root = QStringLiteral("/proc"));

    /** @param elapsed seconds since the last call */
    QList<ProcessSample> read(double elapsed, int cores);
    /** The control group of a single one, without reading the others. */
    QString controlGroup(qint64 pid);
    /** Gives back what the files that stay open take, if nothing is going to be read for a while. */
    void closeFiles();

private:
    struct Known {
        ProcessSample sample;
        QByteArray name; ///< as the kernel has it
        quint64 ticks = 0;
        std::optional<quint64> bytes;
        std::array<quint64, 4> space = {}; ///< what "stat" said of its memory when it was last read
        int readings = 0;
        quint64 round = 0;
        KeptFile stat;
        KeptFile io;
        KeptFile handles;
    };
    void readIdentity(const QString &folder, ProcessSample &sample) const;
    void readMemory(qint64 pid, ProcessSample &sample);
    /** The path of one of its files. It is only valid until the next call. */
    const char *path(qint64 pid, const char *file);

    QString m_root;
    QByteArray m_folder; ///< the same as m_root, with a slash at the end
    QByteArray m_path;
    std::unordered_map<qint64, Known> m_known;
    quint64 m_round = 0;
};
