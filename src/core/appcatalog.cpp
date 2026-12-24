#include "appcatalog.h"

#include "sessions.h"

#include <KService>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDateTime>

using namespace Qt::StringLiterals;

std::optional<AppCatalog::App> SystemCatalog::app(const QString &id) const
{
    if (id.isEmpty()) {
        return {};
    }
    if (const auto known = m_apps.constFind(id); known != m_apps.cend()) {
        return *known;
    }
    std::optional<App> result;
    KService::Ptr service = KService::serviceByStorageId(id);
    if (!service) {
        service = KService::serviceByDesktopName(id);
    }
    if (!service) {
        // X11 programs tend to call themselves in another way.
        service = KService::serviceByDesktopName(id.toLower());
    }
    if (service) {
        result = App{service->desktopEntryName(), service->name(), service->icon(), service->noDisplay()};
    }
    m_apps.insert(id, result);
    return result;
}

QString SystemCatalog::description(const QString &unit, bool ofUser) const
{
    Units &units = m_units[ofUser];
    const auto known = units.descriptions.constFind(unit);
    if (known != units.descriptions.cend()) {
        return *known;
    }
    // Something new has started. Not more than once every few seconds.
    if (QDateTime::currentMSecsSinceEpoch() - units.asked > 5000) {
        load(units, ofUser);
    }
    return units.descriptions.value(unit);
}

QString SystemCatalog::user(uint uid) const
{
    return Sessions::userName(uid);
}

void SystemCatalog::load(Units &units, bool ofUser) const
{
    units.asked = QDateTime::currentMSecsSinceEpoch();
    const auto message =
        QDBusMessage::createMethodCall(u"org.freedesktop.systemd1"_s, u"/org/freedesktop/systemd1"_s, u"org.freedesktop.systemd1.Manager"_s, u"ListUnits"_s);
    const QDBusConnection bus = ofUser ? QDBusConnection::sessionBus() : QDBusConnection::systemBus();
    const QDBusMessage reply = bus.call(message, QDBus::Block, 1000);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
        return;
    }
    units.descriptions.clear();
    const auto list = reply.arguments().constFirst().value<QDBusArgument>();
    list.beginArray();
    while (!list.atEnd()) {
        QString name;
        QString description;
        list.beginStructure();
        list >> name >> description;
        list.endStructure();
        // Without a description, systemd repeats the name.
        units.descriptions.insert(name, description == name ? QString() : description);
    }
    list.endArray();
}
