#include "startup.h"

#include "controlgroup.h"
#include "files.h"

#include <KConfig>
#include <KConfigGroup>
#include <KDesktopFile>
#include <KLocalizedString>
#include <KShell>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace
{
/** "file:group:key:default", as Plasma writes them. */
bool isMet(const QString &condition)
{
    const QStringList parts = condition.split(u':');
    if (parts.size() < 4 || parts[0].isEmpty() || parts[2].isEmpty()) {
        return true;
    }
    return KConfig(parts[0]).group(parts[1]).readEntry(parts[2], parts[3].compare("true"_L1, Qt::CaseInsensitive) == 0);
}

/** Whether systemd would make a service of it, which is how Plasma starts them. */
bool isForThisDesktop(const KDesktopFile &file)
{
    const KConfigGroup group = file.desktopGroup();
    if (group.readEntry("Type") != "Application"_L1
        || group.readEntry("Exec").isEmpty()
        // Those that Plasma starts in another way: they are among the services.
        || group.readEntry("X-systemd-skip", false)) {
        return false;
    }
    // They are for GNOME, unless it says that they are ordinary applications.
    const QString phase = group.readEntry("X-GNOME-Autostart-Phase");
    if (!phase.isEmpty() && phase != "Applications"_L1) {
        return false;
    }
    const QStringList desktops = qEnvironmentVariable("XDG_CURRENT_DESKTOP", u"KDE"_s).split(u':');
    const auto names = [&desktops](const QString &list) {
        return std::ranges::any_of(list.split(u';', Qt::SkipEmptyParts), [&desktops](const QString &name) {
            return desktops.contains(name);
        });
    };
    const QString only = group.readEntry("OnlyShowIn");
    return (only.isEmpty() || names(only)) && !names(group.readEntry("NotShowIn")) && file.tryExec() && isMet(group.readEntry("X-KDE-autostart-condition"));
}

bool isEnabled(const KConfigGroup &group)
{
    return !group.readEntry("Hidden", false) && group.readEntry("X-GNOME-Autostart-enabled", true);
}

/** Without what we change in it. */
QMap<QString, QString> contents(const QString &file)
{
    auto map = KConfig(file, KConfig::SimpleConfig).group(u"Desktop Entry"_s).entryMap();
    map.remove(u"Hidden"_s);
    return map;
}
}

Startup::Startup(const QString &user, const QStringList &system, const QString &aegis, const QString &measures)
    : m_user(user + "/autostart"_L1)
    , m_aegis(aegis)
    , m_measures(measures)
{
    for (const QString &folder : system) {
        m_system << folder + "/autostart"_L1;
    }
}

Startup Startup::standard()
{
    QStringList system = QStandardPaths::standardLocations(QStandardPaths::GenericConfigLocation);
    const QString user = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    system.removeAll(user);
    const QString state = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation);
    return {user, system, state + "/aegis/startup.json"_L1, state + "/taskmanager/startup"_L1};
}

QStringList Startup::folders() const
{
    return QStringList{m_user} + m_system;
}

QStringList Startup::measures() const
{
    return {m_aegis, m_measures};
}

QHash<QString, StartupCost> Startup::costs() const
{
    // Id=app-…@autostart.service and then CPUUsageNSec=…, with an empty line between them.
    QHash<QString, StartupCost> costs;
    QString application;
    for (const QByteArray &line : Files::read(m_measures).split('\n')) {
        if (line.startsWith("Id=")) {
            application = ControlGroup::parse(u"/user.slice/user@0.service/app.slice/"_s + QString::fromUtf8(line.sliced(3))).application;
        } else if (line.startsWith("CPUUsageNSec=")) {
            bool ok = false;
            const quint64 time = line.sliced(13).toULongLong(&ok); // "[not set]" if it did not start
            if (ok && time < quint64(-1)) {
                costs.insert(application, {.cpu = qint64(time / 1000000)});
            }
        }
    }

    // Aegis knows more. Both measure in the same minute, so if ours is much newer it is because
    // Aegis is not there any more.
    constexpr qint64 margin = 600;
    const QFileInfo own(m_measures);
    const qint64 newest = own.exists() ? own.lastModified().toSecsSinceEpoch() - margin : 0;
    const QJsonObject apps = QJsonDocument::fromJson(Files::read(m_aegis)).object()["apps"_L1].toObject();
    for (auto app = apps.constBegin(); app != apps.constEnd(); ++app) {
        const QJsonObject seen = app->toObject();
        if (seen["measured"_L1].toInteger() < newest && costs.contains(app.key())) {
            continue;
        }
        constexpr qint64 longest = 60'000; // how long it looks
        const qint64 time = seen["ready_ms"_L1].toInteger();
        StartupCost cost{.cpu = seen["cpu_ms"_L1].toInteger(), .time = time, .finished = time < longest};
        if (const QJsonValue disk = seen["disk_bytes"_L1]; disk.isDouble()) {
            cost.disk = disk.toInteger();
        }
        costs.insert(app.key(), cost);
    }
    return costs;
}

QList<StartupEntry> Startup::read() const
{
    const QHash<QString, StartupCost> costs = this->costs();
    QList<StartupEntry> result;
    QSet<QString> seen;
    for (const QString &folder : folders()) {
        for (const QString &name : QDir(folder).entryList({u"*.desktop"_s}, QDir::Files)) {
            if (seen.contains(name)) {
                continue;
            }
            seen.insert(name);
            const KDesktopFile file(folder + u'/' + name);
            if (!isForThisDesktop(file)) {
                continue;
            }
            StartupEntry entry;
            entry.id = name.chopped(8);
            entry.name = file.readName();
            entry.icon = file.readIcon();
            entry.command = file.desktopGroup().readEntry("Exec");
            entry.file = file.fileName();
            entry.ofSystem = std::ranges::any_of(m_system, [&name](const QString &other) {
                return QFileInfo::exists(other + u'/' + name);
            });
            entry.enabled = isEnabled(file.desktopGroup());
            if (const auto cost = costs.constFind(entry.id); cost != costs.cend()) {
                entry.cost = *cost;
            }
            result.append(entry);
        }
    }
    return result;
}

QString Startup::setEnabled(const QString &id, bool enabled) const
{
    const QString name = u'/' + id + ".desktop"_L1;
    const QString own = m_user + name;
    QString ofSystem;
    for (const QString &folder : m_system) {
        if (QFileInfo::exists(folder + name)) {
            ofSystem = folder + name;
            break;
        }
    }
    const QString failure = i18nc("@info", "“%1” could not be changed.", id);
    const QFileInfo existing(own);
    if (!existing.exists() || existing.isSymLink()) {
        // A file of the user's own, that is the one that counts. What it was a link to is not
        // to be touched: it may be the one of the menu.
        const QByteArray original = Files::read(existing.isSymLink() ? existing.symLinkTarget() : ofSystem);
        if (original.isEmpty() || !QDir().mkpath(m_user) || (existing.isSymLink() && !QFile::remove(own))) {
            return failure;
        }
        QFile copy(own);
        if (!copy.open(QIODevice::WriteOnly) || copy.write(original) != original.size()) {
            return failure;
        }
    }
    KConfig file(own, KConfig::SimpleConfig);
    KConfigGroup group = file.group(u"Desktop Entry"_s);
    if (enabled) {
        group.deleteEntry("Hidden");
        if (group.hasKey("X-GNOME-Autostart-enabled")) {
            group.writeEntry("X-GNOME-Autostart-enabled", true);
        }
    } else {
        group.writeEntry("Hidden", true);
    }
    if (!file.syncNow()) {
        return failure;
    }
    // If all it did was to turn off the one of the system, it is not needed any more: that way it
    // does not get old when the program is updated.
    if (enabled && !ofSystem.isEmpty() && contents(own) == contents(ofSystem)) {
        QFile::remove(own);
    }
    return {};
}

QString Startup::add(const Program &program, QString *id) const
{
    const QString failure = i18nc("@info", "“%1” could not be added to the startup.", program.name);
    // The one that counts.
    const auto existing = [this](const QString &id) {
        for (const QString &folder : folders()) {
            const QFileInfo file(folder + u'/' + id + ".desktop"_L1);
            if (file.exists() || file.isSymLink()) {
                return file.filePath();
            }
        }
        return QString();
    };
    if (!QDir().mkpath(m_user)) {
        return failure;
    }
    if (!program.file.isEmpty()) {
        *id = QFileInfo(program.file).completeBaseName();
        if (const QString file = existing(*id); !file.isEmpty()) {
            return isForThisDesktop(KDesktopFile(file)) ? setEnabled(*id, true) : failure;
        }
        // The same file, as KDE does it: that is how an application recognizes its own.
        const QByteArray original = Files::read(program.file);
        QFile copy(m_user + u'/' + *id + ".desktop"_L1);
        if (original.isEmpty() || !copy.open(QIODevice::WriteOnly | QIODevice::NewOnly) || copy.write(original) != original.size()) {
            return failure;
        }
    } else {
        QString name = program.name;
        name.replace(u'/', u'-');
        *id = name;
        for (int i = 2; !existing(*id).isEmpty(); ++i) {
            *id = name + u'-' + QString::number(i);
        }
        KConfig file(m_user + u'/' + *id + ".desktop"_L1, KConfig::SimpleConfig);
        KConfigGroup group = file.group(u"Desktop Entry"_s);
        group.writeEntry("Type", "Application");
        group.writeEntry("Name", program.name);
        group.writeEntry("Exec", program.command);
        group.writeEntry("Icon", program.icon);
        if (!file.syncNow()) {
            return failure;
        }
    }
    const QString own = m_user + u'/' + *id + ".desktop"_L1;
    if (!isForThisDesktop(KDesktopFile(own))) {
        QFile::remove(own);
        return failure;
    }
    return {};
}

QString Startup::remove(const QString &id) const
{
    const QString name = u'/' + id + ".desktop"_L1;
    const bool ofSystem = std::ranges::any_of(m_system, [&name](const QString &folder) {
        return QFileInfo::exists(folder + name);
    });
    if (ofSystem || !QFile::moveToTrash(m_user + name)) {
        return i18nc("@info", "“%1” could not be removed from the startup.", id);
    }
    return {};
}
