#pragma once

#include <QDBusConnection>
#include <QHash>
#include <QObject>
#include <QTimer>

struct Service {
    enum State {
        Stopped,
        Running,
        Finished, ///< it did what it had to do, and it counts as started
        Starting,
        Stopping,
        Failed,
    };
    QString unit; ///< with its extension
    bool ofUser = false; ///< managed by the user's own systemd
    QString description;
    QString slice; ///< the group of units it belongs to
    QString file; ///< empty if it is not installed, but made by another program
    State state = Stopped;
    bool masked = false; ///< it cannot be started

    /** Of both managers there can be one with the same name. */
    QString key() const;
};

/** The services of the system and of the user, from systemd. */
class Services : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool watching READ isWatching WRITE setWatching NOTIFY watchingChanged)
public:
    explicit Services(QObject *parent = nullptr);

    QList<Service> list() const;
    bool isWatching() const;
    /** Only while somebody is looking at them. */
    void setWatching(bool watching);

    Q_INVOKABLE void start(const QString &key);
    Q_INVOKABLE void stop(const QString &key);
    Q_INVOKABLE void restart(const QString &key);

    /** What systemd says in two words, such as "active" and "running". */
    static Service::State state(const QString &active, const QString &sub);
    /** Description and group, from the file of the unit. */
    static void readFile(Service &service);

Q_SIGNALS:
    void watchingChanged();
    void changed();
    void failed(const QString &message);

private:
    struct Manager {
        QDBusConnection bus;
        bool ofUser = false;
        QHash<QString, Service> installed; ///< by unit
        QHash<QString, Service> loaded;
        bool asked = false;
    };
    void refresh();
    void readInstalled(Manager &manager);
    void readLoaded(Manager &manager);
    void call(const QString &method, const QString &key);

    Manager m_managers[2];
    QTimer m_timer;
};
