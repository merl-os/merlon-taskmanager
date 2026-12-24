#pragma once

#include <QHash>
#include <QObject>
#include <QTimer>

/**
 * What the disks say about themselves (SMART). Reading it takes privileges, so it is asked to
 * the part of Plasma that watches them, if it is installed.
 */
class DiskHealth : public QObject
{
    Q_OBJECT
public:
    enum State {
        Good,
        Unstable, ///< it works, with signs that it may not last
        Failing,
    };
    explicit DiskHealth(QObject *parent = nullptr);
    /** By the name of the device, such as nvme0n1. Those that say nothing are not there. */
    const QHash<QString, State> &states() const;
    void start();

Q_SIGNALS:
    void changed();

private:
    void ask();
    QHash<QString, State> m_states;
    QTimer m_timer;
};
