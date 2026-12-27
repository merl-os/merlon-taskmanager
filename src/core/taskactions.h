#pragma once

#include <QObject>
#include <QVariantList>

#include <csignal>

class KJob;

/** What can be done with a process or a session. When something goes wrong it says so with failed(). */
class TaskActions : public QObject
{
    Q_OBJECT
public:
    enum Signal {
        Hangup = SIGHUP,
        Interrupt = SIGINT,
        Kill = SIGKILL,
        User1 = SIGUSR1,
        User2 = SIGUSR2,
        Terminate = SIGTERM,
        Resume = SIGCONT,
        Suspend = SIGSTOP,
    };
    Q_ENUM(Signal)

    explicit TaskActions(QObject *parent = nullptr);

    /**
     * Asks the processes to end and, those that are still there after a while, ends them. If
     * they are not the user's, Plasma asks for the password.
     *
     * @param processes maps with pid and startTime
     */
    Q_INVOKABLE void end(const QVariantList &processes);
    /** Only that, once. If they are not the user's, Plasma asks for the password. */
    Q_INVOKABLE void send(const QVariantList &processes, TaskActions::Signal signal);
    /**
     * What these units of the user get from the processor and the disks when others want it too.
     * @param priority a DetailsModel::Priority, up to High
     */
    Q_INVOKABLE void setUnitPriority(const QStringList &units, int priority);
    /**
     * It only counts against the other processes of the same control group.
     * @param priority a DetailsModel::Priority. To raise it, Plasma may ask for the password.
     */
    Q_INVOKABLE void setPriority(const QVariantMap &process, int priority);
    /** The logical processors where it can run, counting from 0. */
    Q_INVOKABLE QVariantList affinity(const QVariantMap &process) const;
    Q_INVOKABLE void setAffinity(const QVariantMap &process, const QVariantList &processors);
    /** How many logical processors there are. */
    Q_INVOKABLE int processors() const;

    /** Its programs stay open, and it takes the password to see them again. */
    Q_INVOKABLE void disconnectSession(const QString &session);
    /** @param own if it is this one: then it is Plasma who asks, as from the menu */
    Q_INVOKABLE void signOut(const QString &session, bool own);
    /** @param module such as kcm_users. In PlasmaCenter if it is installed, or else in Plasma's. */
    Q_INVOKABLE void openSettings(const QString &module);
    Q_INVOKABLE static bool hasSettings(const QString &module);

    /** @param command as in a terminal, or a file, a folder or an address */
    Q_INVOKABLE void run(const QString &command, bool asAdministrator);
    Q_INVOKABLE void showInFolder(const QString &file);
    Q_INVOKABLE void showProperties(const QString &file);
    Q_INVOKABLE void searchOnline(const QString &name);
    Q_INVOKABLE void copy(const QString &text);

    /** How long they have to end by themselves. */
    void setPatience(int milliseconds);

Q_SIGNALS:
    void failed(const QString &message);

private:
    template<typename Call>
    void control(const QVariantMap &process, Call call);
    void launch(const QString &command);
    void start(KJob *job);
    void callLogin(const QString &method, const QString &session);
    void callFileManager(const QString &method, const QString &file);
    int m_patience = 3000;
};
