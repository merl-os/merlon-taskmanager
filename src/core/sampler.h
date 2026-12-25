#pragma once

#include "snapshot.h"

#include <QObject>

#include <memory>

class NetworkUsage;
class Nvidia;
class ProcessReader;
class QTimer;
class SystemReader;

/** Takes a snapshot of the computer every so often. It is meant to live in its own thread. */
class Sampler : public QObject
{
    Q_OBJECT
public:
    explicit Sampler(QObject *parent = nullptr);
    ~Sampler() override;

public Q_SLOTS:
    void start();
    /** @param milliseconds 0 to pause */
    void setInterval(int milliseconds);
    /**
     * @param watched whether the window is on screen. While it is not, the processes are not looked
     * at: only what goes in the graphs, which would have a hole, and in the history.
     */
    void setWatched(bool watched);
    /** @param shown whether what the graphics card consumes is on screen, which takes long to know */
    void setPowerShown(bool shown);
    void sample();

Q_SIGNALS:
    void sampled(const SnapshotPtr &snapshot);

private:
    void sampleTwice();
    void readProcesses(Snapshot &snapshot, qint64 now);
    void readTraffic(Snapshot &snapshot);

    std::unique_ptr<SystemReader> m_system;
    std::unique_ptr<ProcessReader> m_processes;
    std::unique_ptr<Nvidia> m_nvidia;
    NetworkUsage *m_network = nullptr;
    QTimer *m_timer = nullptr;
    QList<UserSample> m_users;
    qint64 m_last = 0; ///< ns
    qint64 m_lastProcesses = 0; ///< ns
    int m_processCount = 0;
    int m_threadCount = 0;
    int m_round = 0;
    int m_interval = 1000;
    bool m_watched = true;
    bool m_powerShown = true; ///< at least the first time, to have something to show at once
};
