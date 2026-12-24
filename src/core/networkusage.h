#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QProcess>

/**
 * What each process sends and receives. The kernel does not keep that account, so it comes from
 * the helper that Plasma installs for its System Monitor, which is allowed to look at the
 * packets. Without it, nobody seems to use the network.
 */
class NetworkUsage : public QObject
{
    Q_OBJECT
public:
    explicit NetworkUsage(QObject *parent = nullptr);
    ~NetworkUsage() override;

    void start();
    /** Bytes per second. */
    QHash<qint64, double> rates() const;
    /** Bytes since the previous time that they were taken. */
    QHash<qint64, qint64> take();
    /** @param line such as "21:26:46|PID|4218|IN|0|OUT|194", or just the time */
    void parse(const QByteArray &line);

private:
    QProcess m_helper;
    QByteArray m_second;
    QHash<qint64, double> m_reading;
    QHash<qint64, double> m_complete;
    QHash<qint64, qint64> m_total;
    QElapsedTimer m_age;
};
