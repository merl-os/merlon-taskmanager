#pragma once

#include "snapshot.h"

/** Reads /proc. Rates need two readings, so the first one has none. */
class ProcessReader
{
public:
    explicit ProcessReader(const QString &root = QStringLiteral("/proc"));

    /** @param elapsed seconds since the last call */
    QList<ProcessSample> read(double elapsed, int cores);

private:
    struct Known {
        ProcessSample sample;
        quint64 ticks = 0;
        std::optional<quint64> bytes;
        int readings = 0;
        quint64 round = 0;
    };
    void readIdentity(const QString &folder, ProcessSample &sample) const;

    QString m_root;
    QHash<qint64, Known> m_known;
    quint64 m_round = 0;
};
