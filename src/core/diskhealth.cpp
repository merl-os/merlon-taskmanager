#include "diskhealth.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QMap>
#include <QVariantMap>

#include <chrono>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

DiskHealth::DiskHealth(QObject *parent)
    : QObject(parent)
{
    // Plasma does not look at them more than once a day.
    m_timer.setInterval(15min);
    connect(&m_timer, &QTimer::timeout, this, &DiskHealth::ask);
}

const QHash<QString, DiskHealth::State> &DiskHealth::states() const
{
    return m_states;
}

void DiskHealth::start()
{
    ask();
    m_timer.start();
}

void DiskHealth::ask()
{
    auto message =
        QDBusMessage::createMethodCall(u"org.kde.kded6"_s, u"/modules/smart/devices"_s, u"org.freedesktop.DBus.ObjectManager"_s, u"GetManagedObjects"_s);
    message.setAutoStartService(false); // who does not have it does not need it for this
    auto watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        if (reply.type() != QDBusMessage::ReplyMessage || reply.signature() != "a{oa{sa{sv}}}"_L1) {
            return;
        }
        QMap<QDBusObjectPath, QMap<QString, QVariantMap>> objects;
        reply.arguments().constFirst().value<QDBusArgument>() >> objects;
        QHash<QString, State> states;
        for (const auto &interfaces : std::as_const(objects)) {
            const QVariantMap device = interfaces.value(u"org.kde.kded.smart.Device"_s);
            const QString path = device[u"path"_s].toString();
            if (!path.isEmpty()) {
                const bool unstable = !device[u"instabilities"_s].toStringList().isEmpty();
                states.insert(path.section(u'/', -1), device[u"failed"_s].toBool() ? Failing : unstable ? Unstable : Good);
            }
        }
        if (states != m_states) {
            m_states = states;
            Q_EMIT changed();
        }
    });
}
