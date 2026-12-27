#include "taskactions.h"
#include "detailsmodel.h"
#include "services.h"

#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <csignal>
#include <sys/resource.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

/** Only with processes that the test itself has started. */
class TaskActionsTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void ends()
    {
        QProcess process;
        process.start(u"sleep"_s, {u"60"_s});
        QVERIFY(process.waitForStarted());
        TaskActions actions;
        QSignalSpy failed(&actions, &TaskActions::failed);
        actions.end({identity(process)});
        QTRY_COMPARE(process.state(), QProcess::NotRunning);
        QCOMPARE(process.exitStatus(), QProcess::CrashExit);
        QCOMPARE(process.exitCode(), SIGTERM);
        QCOMPARE(failed.size(), 0);
    }

    /** One that does not listen, after having had its time. */
    void endsStubborn()
    {
        QProcess process;
        process.start(u"bash"_s, {u"-c"_s, u"trap '' TERM; echo ready; while true; do sleep 0.05; done"_s});
        QVERIFY(process.waitForReadyRead());
        TaskActions actions;
        actions.setPatience(600);
        QElapsedTimer clock;
        clock.start();
        actions.end({identity(process)});
        QTRY_COMPARE(process.state(), QProcess::NotRunning);
        QCOMPARE(process.exitCode(), SIGKILL);
        QCOMPARE_GE(clock.elapsed(), 600);
    }

    /** The pid now belongs to another one: that one must not suffer. */
    void leavesTheNextOneAlone()
    {
        QProcess process;
        process.start(u"sleep"_s, {u"60"_s});
        QVERIFY(process.waitForStarted());
        QVariantMap before = identity(process);
        before[u"startTime"_s] = before[u"startTime"_s].toULongLong() - 1;
        TaskActions actions;
        actions.setPatience(50);
        actions.end({before, QVariantMap{{u"pid"_s, 0}, {u"startTime"_s, 0}}, QVariantMap()});
        QTest::qWait(300);
        QCOMPARE(process.state(), QProcess::Running);
        process.kill();
        process.waitForFinished();
    }

    void sends()
    {
        QProcess process;
        process.start(u"sleep"_s, {u"60"_s});
        QVERIFY(process.waitForStarted());
        const QVariantMap itself = identity(process);
        TaskActions actions;
        QSignalSpy failed(&actions, &TaskActions::failed);
        actions.send({itself}, TaskActions::Suspend);
        QTRY_COMPARE(state(process.processId()), 'T');
        actions.send({itself}, TaskActions::Resume);
        QTRY_COMPARE(state(process.processId()), 'S');

        QVariantMap before = itself;
        before[u"startTime"_s] = before[u"startTime"_s].toULongLong() - 1;
        actions.send({before}, TaskActions::Kill);
        QTest::qWait(100);
        QCOMPARE(process.state(), QProcess::Running);

        // Only the one that was asked for: end() would send another one later.
        actions.send({itself}, TaskActions::User1);
        QTRY_COMPARE(process.state(), QProcess::NotRunning);
        QCOMPARE(process.exitCode(), SIGUSR1);
        QCOMPARE(failed.size(), 0);

        // Nobody could resume the one that is asking, but the others are suspended.
        QProcess other;
        other.start(u"sleep"_s, {u"60"_s});
        QVERIFY(other.waitForStarted());
        actions.send({identity(getpid()), identity(other)}, TaskActions::Suspend);
        QTRY_COMPARE(state(other.processId()), 'T');
        QCOMPARE(failed.size(), 1);
        other.kill();
        other.waitForFinished();
    }

    /** In every thread of the process, and not only in the first one. */
    void slowerAndElsewhere()
    {
        QProcess process;
        process.start(u"sleep"_s, {u"60"_s});
        QVERIFY(process.waitForStarted());
        TaskActions actions;
        QSignalSpy failed(&actions, &TaskActions::failed);
        const QVariantMap itself = identity(process);
        const int pid = process.processId();
        QCOMPARE(getpriority(PRIO_PROCESS, pid), 0);
        actions.setPriority(itself, DetailsModel::BelowNormal);
        QCOMPARE(getpriority(PRIO_PROCESS, pid), 5);
        actions.setPriority(itself, DetailsModel::Low);
        QCOMPARE(getpriority(PRIO_PROCESS, pid), 19);
        actions.setPriority(itself, 99);
        QCOMPARE(getpriority(PRIO_PROCESS, pid), 19);

        const QVariantList all = actions.affinity(itself);
        QVERIFY(!all.isEmpty());
        actions.setAffinity(itself, {all.last()});
        QCOMPARE(actions.affinity(itself), QVariantList{all.last()});
        actions.setAffinity(itself, {}); // nowhere is not possible
        QCOMPARE(actions.affinity(itself), QVariantList{all.last()});
        actions.setAffinity(itself, all);
        QCOMPARE(actions.affinity(itself), all);

        // The pid of another one that came later.
        QVariantMap before = itself;
        before[u"startTime"_s] = before[u"startTime"_s].toULongLong() - 1;
        actions.setAffinity(before, {all.last()});
        QCOMPARE(actions.affinity(itself), all);
        QVERIFY(actions.affinity(before).isEmpty());
        QCOMPARE(failed.size(), 0);
        process.kill();
        process.waitForFinished();
    }

    /**
     * With a unit of the user that was made for this, since it has to be a real one:
     *   systemd-run --user --unit=taskmanager-test sleep 60
     *   TASKMANAGER_TEST_UNIT=taskmanager-test.service taskactionstest unitPriority
     */
    void unitPriority()
    {
        const QString unit = qEnvironmentVariable("TASKMANAGER_TEST_UNIT");
        if (!unit.startsWith("taskmanager-test"_L1)) {
            QSKIP("There is no unit to try it with");
        }
        const QString group = u"/sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service/app.slice/"_s.arg(getuid()) + unit;
        const auto read = [&group](QLatin1StringView name) {
            QFile file(group + name);
            return file.open(QIODevice::ReadOnly) ? file.readAll().trimmed() : QByteArray("unreadable");
        };
        const auto idle = [&read] {
            return read("/cpu.idle"_L1);
        };
        TaskActions actions;
        QSignalSpy failed(&actions, &TaskActions::failed);
        QCOMPARE(idle(), "0");
        for (const auto priority : {DetailsModel::High, DetailsModel::AboveNormal, DetailsModel::BelowNormal, DetailsModel::Low, DetailsModel::Normal}) {
            actions.setUnitPriority({unit}, priority);
            QTRY_COMPARE(read("/cpu.weight"_L1).toInt(), DetailsModel::weight(priority));
            QTRY_COMPARE(read("/io.weight"_L1), "default " + QByteArray::number(DetailsModel::weight(priority)));
        }
        actions.setUnitPriority({unit}, DetailsModel::RealTime); // there is no such thing for them
        QTest::qWait(100);
        QCOMPARE(read("/cpu.weight"_L1), "100");
        actions.setUnitPriority({unit}, DetailsModel::Idle);
        QTRY_COMPARE(idle(), "1");
        QTRY_COMPARE(read("/io.weight"_L1), "default 1");
        actions.setUnitPriority({unit}, DetailsModel::High);
        QTRY_COMPARE(idle(), "0");
        QCOMPARE(read("/cpu.weight"_L1), "1000");
        QCOMPARE(failed.size(), 0);
        actions.setUnitPriority({u"taskmanager-test-that-does-not-exist.service"_s}, DetailsModel::Low);
        QTRY_COMPARE(failed.size(), 1);
    }

    /** With the same unit, but it has to be in a file, to be able to start it again. */
    void services()
    {
        const QString unit = qEnvironmentVariable("TASKMANAGER_TEST_UNIT");
        if (!unit.startsWith("taskmanager-test"_L1)) {
            QSKIP("There is no unit to try it with");
        }
        const QString key = u"user:"_s + unit;
        Services services;
        QSignalSpy failed(&services, &Services::failed);
        const auto state = [&] {
            for (const Service &service : services.list()) {
                if (service.key() == key) {
                    return int(service.state);
                }
            }
            return -1;
        };
        services.setWatching(true);
        QTRY_COMPARE_WITH_TIMEOUT(state(), int(Service::Running), 10000);
        services.stop(key);
        QTRY_COMPARE(state(), int(Service::Stopped));
        services.start(key);
        QTRY_COMPARE(state(), int(Service::Running));
        services.restart(key);
        QTest::qWait(500);
        QTRY_COMPARE(state(), int(Service::Running));
        QCOMPARE(failed.size(), 0);
        services.start(u"user:taskmanager-test-that-does-not-exist.service"_s);
        QTRY_COMPARE(failed.size(), 1);
    }

    void runs()
    {
        const QTemporaryDir folder;
        TaskActions actions;
        QSignalSpy failed(&actions, &TaskActions::failed);
        actions.run(u"  "_s, false);
        actions.run(u"touch '%1/a file'"_s.arg(folder.path()), false);
        QTRY_VERIFY(QFile::exists(folder.filePath(u"a file"_s)));
        QCOMPARE(failed.size(), 0);
        actions.run(u"surely-there-is-no-such-program"_s, false);
        QTRY_COMPARE(failed.size(), 1);
        QVERIFY(failed[0][0].toString().contains("surely-there-is-no-such-program"_L1));
    }

private:
    /** What /proc/<pid>/stat says after the name, which could have anything in it. */
    static QList<QByteArray> stat(qint64 pid)
    {
        QFile file(u"/proc/%1/stat"_s.arg(pid));
        const QByteArray text = file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        return text.sliced(text.lastIndexOf(')') + 1).simplified().split(' ');
    }
    static char state(qint64 pid)
    {
        return stat(pid).first().isEmpty() ? '-' : stat(pid).first().front();
    }
    static QVariantMap identity(qint64 pid)
    {
        return {{u"pid"_s, pid}, {u"startTime"_s, stat(pid).value(19).toULongLong()}};
    }
    static QVariantMap identity(const QProcess &process)
    {
        return identity(process.processId());
    }
};

QTEST_MAIN(TaskActionsTest)
#include "taskactionstest.moc"
