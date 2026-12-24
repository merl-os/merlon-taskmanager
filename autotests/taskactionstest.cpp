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
     *   TASKMANAGER_TEST_UNIT=taskmanager-test.service taskactionstest slowsDown
     */
    void slowsDown()
    {
        const QString unit = qEnvironmentVariable("TASKMANAGER_TEST_UNIT");
        if (!unit.startsWith("taskmanager-test"_L1)) {
            QSKIP("There is no unit to try it with");
        }
        const QString group = u"/sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service/app.slice/"_s.arg(getuid()) + unit;
        const auto idle = [&group] {
            QFile file(group + "/cpu.idle"_L1);
            return file.open(QIODevice::ReadOnly) ? file.readAll().trimmed() : QByteArray("unreadable");
        };
        TaskActions actions;
        QSignalSpy failed(&actions, &TaskActions::failed);
        QCOMPARE(idle(), "0");
        actions.setEfficient({unit}, true);
        QTRY_COMPARE(idle(), "1");
        actions.setEfficient({unit}, false);
        QTRY_COMPARE(idle(), "0");
        QCOMPARE(failed.size(), 0);
        actions.setEfficient({u"taskmanager-test-that-does-not-exist.service"_s}, true);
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
    static QVariantMap identity(const QProcess &process)
    {
        QFile file(u"/proc/%1/stat"_s.arg(process.processId()));
        if (!file.open(QIODevice::ReadOnly)) {
            return {};
        }
        const QByteArray stat = file.readAll();
        return {{u"pid"_s, process.processId()}, {u"startTime"_s, stat.sliced(stat.lastIndexOf(')') + 2).split(' ')[19].toULongLong()}};
    }
};

QTEST_MAIN(TaskActionsTest)
#include "taskactionstest.moc"
