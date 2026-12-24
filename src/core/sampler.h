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
    void sample();

Q_SIGNALS:
    void sampled(const SnapshotPtr &snapshot);

private:
    std::unique_ptr<SystemReader> m_system;
    std::unique_ptr<ProcessReader> m_processes;
    std::unique_ptr<Nvidia> m_nvidia;
    NetworkUsage *m_network = nullptr;
    QTimer *m_timer = nullptr;
    QList<UserSample> m_users;
    qint64 m_last = 0; ///< ns
    int m_round = 0;
    int m_interval = 1000;
};
