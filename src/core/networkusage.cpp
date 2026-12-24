#include "networkusage.h"

#include <QFile>

#include <utility>

using namespace Qt::StringLiterals;

NetworkUsage::NetworkUsage(QObject *parent)
    : QObject(parent)
    , m_helper(this)
{
    connect(&m_helper, &QProcess::readyReadStandardOutput, this, [this] {
        while (m_helper.canReadLine()) {
            parse(m_helper.readLine().trimmed());
        }
    });
}

NetworkUsage::~NetworkUsage()
{
    m_helper.disconnect(this);
    m_helper.terminate();
    if (m_helper.state() != QProcess::NotRunning && !m_helper.waitForFinished(500)) {
        m_helper.kill();
        m_helper.waitForFinished(500);
    }
}

void NetworkUsage::start()
{
    // Fedora's place and that of the distributions that do not use libexec.
    for (const QString &path : {u"/usr/libexec/ksysguard/ksgrd_network_helper"_s, u"/usr/lib/ksysguard/ksgrd_network_helper"_s}) {
        if (QFile::exists(path)) {
            m_helper.setStandardErrorFile(QProcess::nullDevice());
            m_helper.start(path, {});
            return;
        }
    }
}

void NetworkUsage::parse(const QByteArray &line)
{
    const QList<QByteArray> fields = line.split('|');
    if (fields.first() != m_second) {
        // The lines of a second come together, and each figure is what went through in it.
        m_complete = m_reading;
        m_reading.clear();
        m_second = fields.first();
        m_age.start();
    }
    if (fields.size() == 7 && fields[1] == "PID") {
        const qint64 pid = fields[2].toLongLong();
        m_reading[pid] += fields[4].toDouble() + fields[6].toDouble();
        m_total[pid] += fields[4].toLongLong() + fields[6].toLongLong();
    }
}

QHash<qint64, qint64> NetworkUsage::take()
{
    return std::exchange(m_total, {});
}

QHash<qint64, double> NetworkUsage::rates() const
{
    return m_age.isValid() && m_age.elapsed() < 3000 ? m_complete : QHash<qint64, double>();
}
