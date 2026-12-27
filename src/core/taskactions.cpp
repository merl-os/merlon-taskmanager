#include "taskactions.h"

#include "detailsmodel.h"
#include "files.h"

#include <KIO/CommandLauncherJob>
#include <KIO/OpenUrlJob>
#include <KLocalizedString>
#include <KShell>
#include <QClipboard>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <processcore/process_controller.h>

#include <limits>
#include <sched.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

/** One of the properties of a unit, as systemd wants them: (sv). */
struct UnitProperty {
    QString name;
    QDBusVariant value;
};
Q_DECLARE_METATYPE(UnitProperty)

QDBusArgument &operator<<(QDBusArgument &argument, const UnitProperty &property)
{
    argument.beginStructure();
    argument << property.name << property.value;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, UnitProperty &property)
{
    argument.beginStructure();
    argument >> property.name >> property.value;
    argument.endStructure();
    return argument;
}

namespace
{
/** Whether the pid still belongs to the same process, and not to another that came later. */
bool isAlive(const QVariantMap &process)
{
    const QByteArray stat = Files::read(u"/proc/%1/stat"_s.arg(process[u"pid"_s].toLongLong()));
    const QList<QByteArray> fields = stat.sliced(stat.lastIndexOf(')') + 1).simplified().split(' ');
    return fields.size() > 19 && fields[19].toULongLong() == process[u"startTime"_s].toULongLong() && fields[0] != "Z";
}

/** The program that shows it: PlasmaCenter has them all. Empty if the module is not installed. */
QString settingsProgram(const QString &module)
{
    static const bool center = !QStandardPaths::findExecutable(u"plasmacenter"_s).isEmpty();
    const auto isIn = [&module](const QString &folder) {
        return std::ranges::any_of(QCoreApplication::libraryPaths(), [&](const QString &path) {
            return QFile::exists(path + "/plasma/kcms/"_L1 + folder + u'/' + module + ".so"_L1);
        });
    };
    const bool information = isIn(u"kinfocenter"_s);
    if (!information && !isIn(u"systemsettings"_s) && !isIn(u"systemsettings_qwidgets"_s)) {
        return {};
    }
    return center ? u"plasmacenter"_s : information ? u"kinfocenter"_s : u"systemsettings"_s;
}
}

TaskActions::TaskActions(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<UnitProperty>();
    qDBusRegisterMetaType<QList<UnitProperty>>();
}

void TaskActions::setPatience(int milliseconds)
{
    m_patience = milliseconds;
}

void TaskActions::send(const QVariantList &processes, Signal signal)
{
    QList<long long> pids;
    for (const QVariant &item : processes) {
        const QVariantMap process = item.toMap();
        const qint64 pid = process[u"pid"_s].toLongLong();
        if (pid == getpid() && signal == Suspend) {
            Q_EMIT failed(i18nc("@info", "Task Manager cannot suspend itself: it could not be resumed from here."));
        } else if (pid > 1 && isAlive(process)) {
            pids << pid;
        }
    }
    if (pids.isEmpty()) {
        return;
    }
    KSysGuard::ProcessController controller;
    const auto result = controller.sendSignal(pids, signal);
    using Result = KSysGuard::ProcessController::Result;
    // Some may have ended when the first one did: that is not a failure.
    if (result != Result::Success && result != Result::NoSuchProcess && result != Result::UserCancelled) {
        Q_EMIT failed(controller.resultToString(result));
    }
}

void TaskActions::end(const QVariantList &processes)
{
    send(processes, Terminate);
    QTimer::singleShot(m_patience, this, [this, processes] {
        send(processes, Kill);
    });
}

void TaskActions::setUnitPriority(const QStringList &units, int priority)
{
    if (priority < DetailsModel::Idle || priority > DetailsModel::High) {
        return;
    }
    // The largest number takes away the one that was set. 0 is what systemd calls "idle", which the disks do not have.
    const qulonglong weight =
        priority == DetailsModel::Normal ? std::numeric_limits<qulonglong>::max() : DetailsModel::weight(DetailsModel::Priority(priority));
    const QList<UnitProperty> properties{
        {u"CPUWeight"_s, QDBusVariant(weight)},
        {u"IOWeight"_s, QDBusVariant(std::max(weight, 1ULL))},
    };
    for (const QString &unit : units) {
        auto message = QDBusMessage::createMethodCall(u"org.freedesktop.systemd1"_s,
                                                      u"/org/freedesktop/systemd1"_s,
                                                      u"org.freedesktop.systemd1.Manager"_s,
                                                      u"SetUnitProperties"_s);
        // Only until it ends: it is not a setting of the application.
        message << unit << true << QVariant::fromValue(properties);
        auto watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
            const QDBusPendingReply<> reply = *watcher;
            if (reply.isError()) {
                Q_EMIT failed(reply.error().message());
            }
            watcher->deleteLater();
        });
    }
}

template<typename Call>
void TaskActions::control(const QVariantMap &process, Call call)
{
    if (process[u"pid"_s].toLongLong() <= 1 || !isAlive(process)) {
        return;
    }
    // In Linux each thread has its own.
    QList<long long> threads;
    for (const QString &thread : QDir(u"/proc/%1/task"_s.arg(process[u"pid"_s].toLongLong())).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        threads << thread.toLongLong();
    }
    KSysGuard::ProcessController controller;
    const auto result = call(controller, threads);
    using Result = KSysGuard::ProcessController::Result;
    if (result != Result::Success && result != Result::NoSuchProcess && result != Result::UserCancelled) {
        Q_EMIT failed(controller.resultToString(result));
    }
}

void TaskActions::setPriority(const QVariantMap &process, int priority)
{
    if (priority < DetailsModel::Low || priority > DetailsModel::RealTime) {
        return;
    }
    control(process, [priority](KSysGuard::ProcessController &controller, const QList<long long> &threads) {
        return controller.setPriority(threads, DetailsModel::niceness(DetailsModel::Priority(priority)));
    });
}

int TaskActions::processors() const
{
    return sysconf(_SC_NPROCESSORS_CONF);
}

QVariantList TaskActions::affinity(const QVariantMap &process) const
{
    QVariantList result;
    cpu_set_t set;
    CPU_ZERO(&set);
    if (isAlive(process) && sched_getaffinity(process[u"pid"_s].toLongLong(), sizeof set, &set) == 0) {
        for (int i = 0; i < std::min(processors(), CPU_SETSIZE); ++i) {
            if (CPU_ISSET(i, &set)) {
                result << i;
            }
        }
    }
    return result;
}

void TaskActions::setAffinity(const QVariantMap &process, const QVariantList &processors)
{
    if (processors.isEmpty()) {
        return;
    }
    control(process, [&processors](KSysGuard::ProcessController &controller, const QList<long long> &threads) {
        return controller.setAffinity(threads, processors);
    });
}

void TaskActions::callLogin(const QString &method, const QString &session)
{
    auto message = QDBusMessage::createMethodCall(u"org.freedesktop.login1"_s, u"/org/freedesktop/login1"_s, u"org.freedesktop.login1.Manager"_s, method);
    message << session;
    // That of another user asks for the password.
    message.setInteractiveAuthorizationAllowed(true);
    auto watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message, 5 * 60 * 1000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        const QDBusPendingReply<> reply = *watcher;
        if (reply.isError() && reply.error().type() != QDBusError::AccessDenied) {
            Q_EMIT failed(reply.error().message());
        }
        watcher->deleteLater();
    });
}

void TaskActions::disconnectSession(const QString &session)
{
    callLogin(u"LockSession"_s, session);
}

void TaskActions::signOut(const QString &session, bool own)
{
    if (own) {
        QDBusConnection::sessionBus().asyncCall(
            QDBusMessage::createMethodCall(u"org.kde.LogoutPrompt"_s, u"/LogoutPrompt"_s, u"org.kde.LogoutPrompt"_s, u"promptLogout"_s));
    } else {
        callLogin(u"TerminateSession"_s, session);
    }
}

bool TaskActions::hasSettings(const QString &module)
{
    return !settingsProgram(module).isEmpty();
}

void TaskActions::openSettings(const QString &module)
{
    if (const QString program = settingsProgram(module); !program.isEmpty()) {
        launch(program + u' ' + KShell::quoteArg(module));
    }
}

void TaskActions::launch(const QString &command)
{
    // KIO gives it a control group of its own, so it is not taken for a part of this one.
    auto job = new KIO::CommandLauncherJob(command, this);
    job->setWorkingDirectory(QDir::homePath());
    start(job);
}

void TaskActions::start(KJob *job)
{
    connect(job, &KJob::result, this, [this, job] {
        if (job->error() && job->error() != KJob::KilledJobError) {
            Q_EMIT failed(job->errorString());
        }
    });
    job->start();
}

void TaskActions::run(const QString &command, bool asAdministrator)
{
    const QString text = command.trimmed();
    if (text.isEmpty()) {
        return;
    }
    const QString path = KShell::tildeExpand(text);
    const QFileInfo file(path);
    const QUrl url(text);
    const bool isAddress = url.isValid() && url.scheme().size() > 1 && !text.contains(u' ');
    if (!asAdministrator && (isAddress || (file.isAbsolute() && file.exists() && (file.isDir() || !file.isExecutable())))) {
        start(new KIO::OpenUrlJob(isAddress ? url : QUrl::fromLocalFile(path), this));
        return;
    }
    // Once it is in the hands of the shell, nobody would say that it does not exist.
    KShell::Errors error = KShell::NoError;
    const QStringList words = KShell::splitArgs(path, KShell::AbortOnMeta, &error);
    if (error == KShell::NoError && !words.isEmpty() && QStandardPaths::findExecutable(words.first()).isEmpty()) {
        Q_EMIT failed(i18nc("@info", "“%1” could not be found. Make sure that the name is right and try again.", words.first()));
        return;
    }
    launch(asAdministrator ? u"pkexec "_s + text : text);
}

void TaskActions::callFileManager(const QString &method, const QString &file)
{
    auto message =
        QDBusMessage::createMethodCall(u"org.freedesktop.FileManager1"_s, u"/org/freedesktop/FileManager1"_s, u"org.freedesktop.FileManager1"_s, method);
    message << QStringList{QUrl::fromLocalFile(file).toString()} << QString();
    QDBusConnection::sessionBus().asyncCall(message);
}

void TaskActions::showInFolder(const QString &file)
{
    callFileManager(u"ShowItems"_s, file);
}

void TaskActions::showProperties(const QString &file)
{
    callFileManager(u"ShowItemProperties"_s, file);
}

void TaskActions::searchOnline(const QString &name)
{
    QUrl url(u"https://duckduckgo.com/"_s);
    QUrlQuery query;
    query.addQueryItem(u"q"_s, name);
    url.setQuery(query);
    QDesktopServices::openUrl(url);
}

void TaskActions::copy(const QString &text)
{
    QGuiApplication::clipboard()->setText(text);
}
