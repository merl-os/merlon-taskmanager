#include "services.h"

#include "controlgroup.h"
#include "files.h"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

using namespace Qt::StringLiterals;

namespace
{
QDBusMessage message(const QString &method)
{
    return QDBusMessage::createMethodCall(u"org.freedesktop.systemd1"_s, u"/org/freedesktop/systemd1"_s, u"org.freedesktop.systemd1.Manager"_s, method);
}

QString defaultSlice(bool ofUser)
{
    return ofUser ? u"app.slice"_s : u"system.slice"_s;
}

/** What starts an application is not one of the services of the computer. */
bool isApplication(const QString &unit)
{
    return unit.startsWith("app-"_L1) || unit.startsWith("dbus-:"_L1);
}
}

QString Service::key() const
{
    return (ofUser ? "user:"_L1 : "system:"_L1) + unit;
}

Services::Services(QObject *parent)
    : QObject(parent)
    , m_managers{{QDBusConnection::systemBus(), false, {}, {}, false}, {QDBusConnection::sessionBus(), true, {}, {}, false}}
{
    m_timer.setInterval(2000);
    connect(&m_timer, &QTimer::timeout, this, &Services::refresh);
}

QList<Service> Services::list() const
{
    QList<Service> result;
    for (const Manager &manager : m_managers) {
        result += manager.loaded.values();
        for (const Service &service : manager.installed) {
            if (!manager.loaded.contains(service.unit)) {
                result += service;
            }
        }
    }
    return result;
}

bool Services::isWatching() const
{
    return m_timer.isActive();
}

void Services::setWatching(bool watching)
{
    if (watching == isWatching()) {
        return;
    }
    if (watching) {
        m_timer.start();
        for (Manager &manager : m_managers) {
            // systemd takes its time to look for the files, and they seldom change.
            readInstalled(manager);
        }
        refresh();
    } else {
        m_timer.stop();
    }
    Q_EMIT watchingChanged();
}

void Services::refresh()
{
    for (Manager &manager : m_managers) {
        readLoaded(manager);
    }
}

Service::State Services::state(const QString &active, const QString &sub)
{
    return active == "active"_L1 || active == "reloading"_L1 || active == "refreshing"_L1 ? (sub == "exited"_L1 ? Service::Finished : Service::Running)
        : active == "activating"_L1                                                       ? Service::Starting
        : active == "deactivating"_L1                                                     ? Service::Stopping
        : active == "failed"_L1                                                           ? Service::Failed
                                                                                          : Service::Stopped;
}

void Services::readFile(Service &service)
{
    for (const QByteArray &line : Files::read(service.file).split('\n')) {
        if (line.startsWith("Description=")) {
            service.description = QString::fromUtf8(line.sliced(12).trimmed());
        } else if (line.startsWith("Slice=")) {
            service.slice = QString::fromUtf8(line.sliced(6).trimmed());
        }
    }
}

void Services::readInstalled(Manager &manager)
{
    if (manager.asked) {
        return;
    }
    manager.asked = true;
    auto message = ::message(u"ListUnitFilesByPatterns"_s);
    message << QStringList() << QStringList{u"*.service"_s};
    auto watcher = new QDBusPendingCallWatcher(manager.bus.asyncCall(message, 30000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, &manager, watcher] {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        if (reply.type() != QDBusMessage::ReplyMessage) {
            manager.asked = false;
            return;
        }
        manager.installed.clear();
        const auto list = reply.arguments().constFirst().value<QDBusArgument>();
        list.beginArray();
        while (!list.atEnd()) {
            Service service;
            QString state;
            list.beginStructure();
            list >> service.file >> state;
            list.endStructure();
            service.unit = service.file.section(u'/', -1);
            // An alias is another name of one that is already there, and a template is not one yet.
            if (state == "alias"_L1 || service.unit.contains("@."_L1) || isApplication(service.unit)) {
                continue;
            }
            service.ofUser = manager.ofUser;
            service.masked = state.startsWith("masked"_L1);
            service.slice = defaultSlice(manager.ofUser);
            readFile(service);
            manager.installed.insert(service.unit, service);
        }
        list.endArray();
        Q_EMIT changed();
    });
}

void Services::readLoaded(Manager &manager)
{
    auto message = ::message(u"ListUnitsByPatterns"_s);
    message << QStringList() << QStringList{u"*.service"_s};
    auto watcher = new QDBusPendingCallWatcher(manager.bus.asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, &manager, watcher] {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        if (reply.type() != QDBusMessage::ReplyMessage) {
            return;
        }
        manager.loaded.clear();
        const auto list = reply.arguments().constFirst().value<QDBusArgument>();
        list.beginArray();
        while (!list.atEnd()) {
            QString unit;
            QString description;
            QString load;
            QString active;
            QString sub;
            list.beginStructure();
            list >> unit >> description >> load >> active >> sub;
            list.endStructure();
            const Service::State state = this->state(active, sub);
            // Others may mention one that is not installed.
            if (isApplication(unit) || (load == "not-found"_L1 && state == Service::Stopped)) {
                continue;
            }
            Service service = manager.installed.value(unit);
            service.unit = unit;
            service.ofUser = manager.ofUser;
            service.state = state;
            service.masked = load == "masked"_L1;
            // Without a description, systemd repeats the name.
            service.description = description == unit ? service.description : description;
            if (service.slice.isEmpty()) {
                service.slice = defaultSlice(manager.ofUser);
            }
            manager.loaded.insert(unit, service);
        }
        list.endArray();
        Q_EMIT changed();
    });
}

void Services::start(const QString &key)
{
    call(u"StartUnit"_s, key);
}

void Services::stop(const QString &key)
{
    call(u"StopUnit"_s, key);
}

void Services::restart(const QString &key)
{
    call(u"RestartUnit"_s, key);
}

void Services::call(const QString &method, const QString &key)
{
    const Manager &manager = m_managers[key.startsWith("user:"_L1)];
    auto message = ::message(method);
    message << key.section(u':', 1) << u"replace"_s;
    // Those of the system ask for the password, and somebody has to have the time to type it.
    message.setInteractiveAuthorizationAllowed(true);
    auto watcher = new QDBusPendingCallWatcher(manager.bus.asyncCall(message, 5 * 60 * 1000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        // Not to give the password is not a failure.
        if (reply.isError() && reply.error().name() != "org.freedesktop.DBus.Error.InteractiveAuthorizationRequired"_L1
            && reply.error().type() != QDBusError::AccessDenied) {
            Q_EMIT failed(reply.error().message());
        }
        refresh();
    });
}
