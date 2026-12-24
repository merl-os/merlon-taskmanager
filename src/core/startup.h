#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

/** What an application used the last time that it opened by itself. Times are in ms. */
struct StartupCost {
    qint64 cpu = 0;
    std::optional<qint64> disk = {}; ///< bytes read and written
    std::optional<qint64> time = {}; ///< until it finished loading
    bool finished = true; ///< if not, it was still busy after that time
};

/** A program that opens by itself when the session starts. */
struct StartupEntry {
    QString id; ///< name of its .desktop file, without the extension
    QString name;
    QString icon;
    QString command;
    QString file; ///< the one that counts
    bool ofSystem = false; ///< it came with a package, and not only for this user
    bool enabled = true;
    std::optional<StartupCost> cost; ///< if it was measured
};

/** What to open, as somebody chose it. */
struct Program {
    QString file; ///< its .desktop, if it is one of those installed
    QString name;
    QString command;
    QString icon;
};

/** The folders where they are. The user's goes before those of the system. */
class Startup
{
public:
    /**
     * @param user, system those of the settings, without "autostart"
     * @param aegis what the monitor of Aegis measured, which follows each one while it opens
     * @param measures what taskmanager-startup.service left written, for when there is no Aegis
     */
    Startup(const QString &user, const QStringList &system, const QString &aegis, const QString &measures);
    /** Those of this computer. */
    static Startup standard();

    /** Only those that this desktop would start, and that are not one of its own services. */
    QList<StartupEntry> read() const;
    /** From the next time on. @return what went wrong, or nothing */
    QString setEnabled(const QString &id, bool enabled) const;
    /**
     * From the next time on, only for this user. If it was already there, it is enabled.
     * @param id returns the one that it has now
     * @return what went wrong, or nothing
     */
    QString add(const Program &program, QString *id) const;
    /** To the wastebasket. Only one that is not of the system. @return what went wrong, or nothing */
    QString remove(const QString &id) const;
    QStringList folders() const;
    /** Where the costs are. They may not exist yet. */
    QStringList measures() const;

private:
    QHash<QString, StartupCost> costs() const;

    QString m_user;
    QStringList m_system;
    QString m_aegis;
    QString m_measures;
};
