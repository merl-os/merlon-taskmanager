#include "sampler.h"

#include "controlgroup.h"
#include "networkusage.h"
#include "nvidia.h"
#include "processreader.h"
#include "sessions.h"
#include "systemreader.h"

#include <QSet>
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
    sample();
    // The first reading has no rates: the second one does not need to wait so long.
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

void Sampler::sample()
{
    const qint64 now = std::chrono::steady_clock::now().time_since_epoch().count();
    const double elapsed = m_last > 0 ? (now - m_last) / 1e9 : 0;
    m_last = now;

    auto snapshot = std::make_shared<Snapshot>();
    snapshot->interval = elapsed;
    m_system->read(*snapshot, elapsed);
    snapshot->processes = m_processes->read(elapsed, m_system->cores());
    const QHash<qint64, double> network = m_network->rates();
    const QHash<qint64, qint64> networkBytes = m_network->take();
    QSet<QString> units;
    for (ProcessSample &process : snapshot->processes) {
        process.network = network.value(process.pid);
        process.networkBytes = networkBytes.value(process.pid);
        snapshot->cpu.processes += process.kernel ? 0 : 1;
        snapshot->cpu.threads += process.threads;
        const QString path = ControlGroup::parse(process.cgroup).path;
        if (!path.isEmpty()) {
            units.insert(path);
        }
    }
    m_system->readUnits(*snapshot, units.values(), elapsed);
    m_nvidia->read(*snapshot);
    if (m_round++ % 3 == 0) {
        m_users = Sessions::read();
    }
    snapshot->users = m_users;
    Q_EMIT sampled(snapshot);
}
