#include "sampler.h"

#include "networkusage.h"
#include "nvidia.h"
#include "processreader.h"
#include "sessions.h"
#include "systemreader.h"

#include <QTimer>

#include <chrono>

Sampler::Sampler(QObject *parent)
    : QObject(parent)
{
}

Sampler::~Sampler() = default;

void Sampler::start()
{
    // Here and not in the constructor, to be made in the thread that will use them.
    m_system = std::make_unique<SystemReader>();
    m_processes = std::make_unique<ProcessReader>();
    m_nvidia = std::make_unique<Nvidia>();
    m_network = new NetworkUsage(this);
    m_network->start();
    m_timer = new QTimer(this);
    m_timer->setTimerType(Qt::PreciseTimer);
    connect(m_timer, &QTimer::timeout, this, &Sampler::sample);
    sampleTwice();
}

void Sampler::sampleTwice()
{
    sample();
    // The first reading has no rates, or only those of a long time: the second one does not need to wait so long.
    QTimer::singleShot(300, this, [this] {
        sample();
        setInterval(m_interval);
    });
}

void Sampler::setInterval(int milliseconds)
{
    m_interval = milliseconds;
    if (!m_timer) {
        return;
    }
    if (milliseconds > 0) {
        m_timer->start(milliseconds);
    } else {
        m_timer->stop();
    }
}

void Sampler::setWatched(bool watched)
{
    if (watched == m_watched) {
        return;
    }
    m_watched = watched;
    if (!m_timer) {
        return;
    }
    if (!watched) {
        m_processes->closeFiles();
        m_system->closeFiles();
    } else if (m_interval > 0) {
        sampleTwice();
    }
}

void Sampler::setPowerShown(bool shown)
{
    m_powerShown = shown;
}

void Sampler::sample()
{
    const qint64 now = std::chrono::steady_clock::now().time_since_epoch().count();
    const double elapsed = m_last > 0 ? (now - m_last) / 1e9 : 0;
    m_last = now;

    auto snapshot = std::make_shared<Snapshot>();
    snapshot->interval = elapsed;
    snapshot->brief = !m_watched;
    m_system->read(*snapshot, elapsed);
    if (m_watched) {
        readProcesses(*snapshot, now);
    } else {
        readTraffic(*snapshot);
    }
    m_nvidia->read(*snapshot, m_powerShown);
    if (m_round++ % 3 == 0 && m_watched) {
        m_users = Sessions::read();
    }
    snapshot->users = m_users;
    Q_EMIT sampled(snapshot);
}

void Sampler::readProcesses(Snapshot &snapshot, qint64 now)
{
    const double elapsed = m_lastProcesses > 0 ? (now - m_lastProcesses) / 1e9 : 0;
    m_lastProcesses = now;
    snapshot.processes = m_processes->read(elapsed, m_system->cores());
    const QHash<qint64, double> network = m_network->rates();
    const QHash<qint64, qint64> networkBytes = m_network->take();
    for (ProcessSample &process : snapshot.processes) {
        process.network = network.value(process.pid);
        process.networkBytes = networkBytes.value(process.pid);
        snapshot.cpu.processes += process.kernel ? 0 : 1;
        snapshot.cpu.threads += process.threads;
    }
    m_processCount = snapshot.cpu.processes;
    m_threadCount = snapshot.cpu.threads;
    m_system->readUnits(snapshot, elapsed);
}

void Sampler::readTraffic(Snapshot &snapshot)
{
    for (const auto &[pid, bytes] : m_network->take().asKeyValueRange()) {
        if (bytes > 0) {
            ProcessSample process;
            process.pid = pid;
            process.networkBytes = bytes;
            process.cgroup = m_processes->controlGroup(pid);
            snapshot.processes.append(process);
        }
    }
    snapshot.cpu.processes = m_processCount;
    snapshot.cpu.threads = m_threadCount;
}
