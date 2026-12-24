#include "sessions.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QSysInfo>

#include <cstdlib>
#include <memory>
#include <pwd.h>
#include <systemd/sd-login.h>
#include <unistd.h>
#include <vector>

using namespace Qt::StringLiterals;

namespace
{
struct Account {
    QString name;
    QString fullName;
    QString home;
};

Account account(uint uid)
{
    // Both the reader's thread and the tables ask, and always for the same few.
    static QMutex mutex;
    static QHash<uint, Account> known;
    const QMutexLocker lock(&mutex);
    if (const auto found = known.constFind(uid); found != known.cend()) {
        return *found;
    }
    Account result{QString::number(uid), {}, {}};
    passwd entry = {};
    passwd *found = nullptr;
    std::vector<char> buffer(16384);
    if (getpwuid_r(uid, &entry, buffer.data(), buffer.size(), &found) == 0 && found) {
        // The full name comes with other things that nobody fills in: "Ada Lovelace,,,".
        result = {QString::fromLocal8Bit(found->pw_name), QString::fromLocal8Bit(found->pw_gecos).section(u',', 0, 0), QFile::decodeName(found->pw_dir)};
    }
    known.insert(uid, result);
    return result;
}

/** What libsystemd answers, which has to be freed. Empty if it does not know. */
template<typename Question, typename Subject>
QByteArray ask(Question question, Subject about)
{
    char *text = nullptr;
    const int status = question(about, &text);
    const std::unique_ptr<char, decltype(&std::free)> owner(text, std::free);
    return status >= 0 && text ? QByteArray(text) : QByteArray();
}
}

QString Sessions::userName(uint uid)
{
    return account(uid).name;
}

QString Sessions::accountName(const QString &user)
{
    return user + u'@' + QSysInfo::machineHostName();
}

QList<UserSample> Sessions::read()
{
    QList<UserSample> result;
    uid_t *list = nullptr;
    const int count = sd_get_uids(&list);
    const std::unique_ptr<uid_t, decltype(&std::free)> owner(list, std::free);
    for (int i = 0; i < count; ++i) {
        UserSample user;
        user.uid = list[i];
        // The one it uses to be in front of the computer. Without it, only their services are left.
        const QByteArray session = ask(sd_uid_get_display, list[i]);
        if (session.isEmpty() || ask(sd_session_get_class, session.constData()) != "user") {
            continue; // the login screen has a session too
        }
        const QByteArray state = ask(sd_session_get_state, session.constData());
        if (state == "closing") {
            continue;
        }
        const Account account = ::account(user.uid);
        user.session = QString::fromLatin1(session);
        user.connected = state == "active" || sd_session_is_remote(session.constData()) > 0;
        user.name = account.name;
        user.fullName = account.fullName;
        for (const QString &file : QStringList{"/var/lib/AccountsService/icons/"_L1 + account.name, account.home + "/.face"_L1}) {
            if (QFileInfo(file).isReadable()) {
                user.picture = file;
                break;
            }
        }
        result.append(user);
    }
    return result;
}
