#include "detailsmodel.h"
#include "fakefiles.h"
#include "historymodel.h"
#include "packages.h"
#include "servicesmodel.h"
#include "startupmodel.h"

#include <QAbstractItemModelTester>
#include <QLocale>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

#include <unistd.h>

using namespace Qt::StringLiterals;

namespace
{
const QString s_app = u"/user.slice/user-1000.slice/user@1000.service/app.slice/app-org.example.editor-2.scope"_s;

class FakeCatalog : public AppCatalog
{
public:
    std::optional<App> app(const QString &id) const override
    {
        return id == "org.example.editor"_L1 ? std::optional(App{id, u"Editor"_s, u"editor"_s, false}) : std::nullopt;
    }
    QString description(const QString &unit, bool) const override
    {
        return unit == "network.service"_L1 ? u"The network"_s : QString();
    }
    QString user(uint uid) const override
    {
        return uid == 0 ? u"root"_s : u"someone"_s;
    }
};

ProcessSample process(qint64 pid, qint64 parent, const QString &name, const QString &cgroup)
{
    ProcessSample sample;
    sample.pid = pid;
    sample.parent = parent;
    sample.startTime = pid * 10;
    sample.name = name;
    sample.command = u"/usr/bin/"_s + name;
    sample.cgroup = cgroup;
    sample.uid = cgroup == s_app ? 1000 : 0;
    sample.threads = 2;
    sample.architecture = ProcessSample::X64;
    return sample;
}

std::shared_ptr<Snapshot> typical()
{
    auto snapshot = std::make_shared<Snapshot>();
    snapshot->interval = 1;
    snapshot->cpu.load.total = 0.25;
    snapshot->cpu.cores.resize(4);
    ProcessSample editor = process(20, 1, u"editor"_s, s_app);
    editor.memory = 2101248;
    editor.sharedMemory = 1024;
    editor.cpu = 0.07;
    editor.disk = 0;
    editor.reads = 12;
    editor.niceness = 5;
    ProcessSample shell = process(21, 20, u"bash"_s, s_app);
    shell.stopped = true;
    shell.command = u"bash -c \"one\n  two\""_s;
    ProcessSample thread = process(2, 0, u"kthreadd"_s, {});
    thread.kernel = true;
    ProcessSample other = process(3, 2, u"kworker"_s, {});
    other.kernel = true;
    snapshot->processes << editor << shell << process(22, 21, u"make"_s, s_app) << thread << other
                        << process(40, 1, u"networkd"_s, u"/system.slice/network.service"_s);
    return snapshot;
}

QStringList column(const QAbstractItemModel &model, const QByteArray &role)
{
    QStringList result;
    for (int i = 0; i < model.rowCount(); ++i) {
        result << model.index(i, 0).data(model.roleNames().key(role)).toString();
    }
    return result;
}

QString cell(const QAbstractItemModel &model, const QString &name, const QByteArray &role)
{
    const qsizetype row = column(model, "name").indexOf(name);
    return row < 0 ? u"there is no such row"_s : column(model, role)[row];
}
}

/** The tables of the pages that are a plain list. */
class TablesTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    }

    void details()
    {
        DetailsModel model(&m_catalog, nullptr);
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        model.setSnapshot(typical());
        QCOMPARE(column(model, "name"), QStringList({u"bash"_s, u"editor"_s, u"make"_s, u"networkd"_s, u"System Idle Process"_s, u"System kernel"_s}));
        QCOMPARE(cell(model, u"editor"_s, "pid"), u"20"_s);
        QCOMPARE(cell(model, u"editor"_s, "status"), u"Running"_s);
        QCOMPARE(cell(model, u"bash"_s, "status"), u"Suspended"_s);
        QCOMPARE(cell(model, u"editor"_s, "user"), u"someone"_s);
        QCOMPARE(cell(model, u"editor"_s, "cpu"), u"07"_s);
        QCOMPARE(cell(model, u"editor"_s, "memory"), u"2,052 K"_s);
        QCOMPARE(cell(model, u"editor"_s, "workingSet"), u"2,053 K"_s);
        QCOMPARE(cell(model, u"editor"_s, "architecture"), u"x64"_s);
        QCOMPARE(cell(model, u"editor"_s, "basePriority"), u"Below normal"_s);
        QCOMPARE(cell(model, u"editor"_s, "elevated"), u"No"_s);
        QCOMPARE(cell(model, u"editor"_s, "reads"), u"12"_s);
        QCOMPARE(cell(model, u"networkd"_s, "reads"), u"—"_s); // of another user
        QCOMPARE(cell(model, u"networkd"_s, "elevated"), u"Yes"_s);
        QCOMPARE(cell(model, u"editor"_s, "description"), u"Editor"_s);
        QCOMPARE(cell(model, u"editor"_s, "icon"), u"editor"_s);
        QCOMPARE(cell(model, u"networkd"_s, "description"), u"The network"_s);
        QCOMPARE(cell(model, u"bash"_s, "command"), u"bash -c \"one two\""_s);
        QCOMPARE(cell(model, u"System Idle Process"_s, "cpu"), u"75"_s);
        QCOMPARE(cell(model, u"System Idle Process"_s, "pid"), u"0"_s);
        QCOMPARE(cell(model, u"System Idle Process"_s, "cpuTime"), QString());
        QCOMPARE(cell(model, u"System kernel"_s, "threads"), u"4"_s);

        model.sortBy(DetailsModel::Memory);
        QVERIFY(model.sortDescending());
        QCOMPARE(column(model, "name").first(), u"editor"_s);
        model.sortBy(DetailsModel::Pid);
        QCOMPARE(column(model, "pid"), QStringList({u"0"_s, u"2"_s, u"20"_s, u"21"_s, u"22"_s, u"40"_s}));
        model.sortBy(DetailsModel::Pid);
        QCOMPARE(column(model, "pid").first(), u"40"_s);
        // Whatever the order is, nothing is lost.
        for (int i = DetailsModel::Name; i <= DetailsModel::Description; ++i) {
            model.sortBy(i);
            QCOMPARE(model.rowCount(), 6);
        }
        model.setFilter(u"40"_s);
        QCOMPARE(column(model, "name"), QStringList{u"networkd"_s});
    }

    /** A program that nobody packaged is not the terminal where it was opened. */
    void descriptions()
    {
        auto snapshot = typical();
        ProcessSample mine = process(30, 20, u"mine"_s, s_app);
        mine.command = u"/var/home/someone/bin/mine"_s;
        ProcessSample inside = process(31, 20, u"helper"_s, s_app);
        inside.command = u"/app/bin/helper"_s;
        ProcessSample alone = process(41, 1, u"alone"_s, u"/system.slice/other.service"_s);
        snapshot->processes << mine << inside << alone;
        Packages packages(u"/no/such/rpm"_s);
        DetailsModel model(&m_catalog, &packages);
        model.setSnapshot(snapshot);
        QCOMPARE(cell(model, u"editor"_s, "description"), u"Editor"_s);
        QCOMPARE(cell(model, u"mine"_s, "description"), u"mine"_s);
        QCOMPARE(cell(model, u"helper"_s, "description"), u"Editor"_s);
        QCOMPARE(cell(model, u"alone"_s, "description"), u"alone"_s);
    }

    /** The window comes back with the same row chosen. */
    void nobodyLooking()
    {
        DetailsModel model(&m_catalog, nullptr);
        model.setSnapshot(typical());
        const int rows = model.rowCount();
        model.select(model.index(1).data(DetailsModel::KeyRole).toString());
        const QString key = model.selectedKey();
        QVERIFY(!key.isEmpty());
        auto brief = std::make_shared<Snapshot>();
        brief->brief = true;
        model.setSnapshot(brief);
        QCOMPARE(model.rowCount(), rows);
        QCOMPARE(model.selectedKey(), key);
    }

    void detailsSelection()
    {
        DetailsModel model(&m_catalog, nullptr);
        model.setSnapshot(typical());
        QVERIFY(model.selection().isEmpty());
        model.selectProcess(20);
        QVariantMap chosen = model.selection();
        QCOMPARE(chosen[u"name"_s], u"editor"_s);
        QCOMPARE(chosen[u"priority"_s].toInt(), DetailsModel::BelowNormal);
        QCOMPARE(chosen[u"service"_s], QString());
        QCOMPARE(chosen[u"processes"_s].toList().size(), 1);
        QCOMPARE(chosen[u"processes"_s].toList()[0].toMap()[u"startTime"_s].toInt(), 200);
        // It, what it started, and what that one did.
        QCOMPARE(pids(chosen[u"tree"_s]), QList<int>({20, 21, 22}));
        model.selectProcess(21);
        QCOMPARE(pids(model.selection()[u"tree"_s]), QList<int>({21, 22}));
        model.selectProcess(40);
        QCOMPARE(model.selection()[u"service"_s], u"system:network.service"_s);
        // Any of the kernel's threads, and nobody: there is nothing to end.
        model.selectProcess(3);
        chosen = model.selection();
        QCOMPARE(chosen[u"name"_s], u"System kernel"_s);
        QVERIFY(!chosen[u"canEnd"_s].toBool());
        QVERIFY(chosen[u"tree"_s].toList().isEmpty());
        QVERIFY(chosen[u"processes"_s].toList().isEmpty());
        model.selectProcess(12345);
        QCOMPARE(model.selection()[u"name"_s], u"System kernel"_s); // no such one: it stays
    }

    /** Two that say that they are the father of each other, which could be read in between. */
    void treesInCircle()
    {
        auto snapshot = std::make_shared<Snapshot>();
        snapshot->processes << process(50, 51, u"a"_s, s_app) << process(51, 50, u"b"_s, s_app);
        DetailsModel model(&m_catalog, nullptr);
        model.setSnapshot(snapshot);
        model.selectProcess(50);
        QCOMPARE(pids(model.selection()[u"tree"_s]), QList<int>({50, 51}));
    }

    void priorities()
    {
        ProcessSample sample;
        for (const auto priority :
             {DetailsModel::Low, DetailsModel::BelowNormal, DetailsModel::Normal, DetailsModel::AboveNormal, DetailsModel::High, DetailsModel::RealTime}) {
            sample.niceness = DetailsModel::niceness(priority);
            QCOMPARE(DetailsModel::priority(sample), priority);
            if (priority != DetailsModel::RealTime) { // an application cannot have it
                QCOMPARE(DetailsModel::priorityOfWeight(DetailsModel::weight(priority)), priority);
            }
        }
        QCOMPARE(DetailsModel::priorityOfWeight(DetailsModel::weight(DetailsModel::Idle)), DetailsModel::Idle);
        // What others may have set.
        QCOMPARE(DetailsModel::priorityOfWeight(1), DetailsModel::Low);
        QCOMPARE(DetailsModel::priorityOfWeight(99), DetailsModel::BelowNormal);
        QCOMPARE(DetailsModel::priorityOfWeight(500), DetailsModel::AboveNormal);
        QCOMPARE(DetailsModel::priorityOfWeight(10000), DetailsModel::High);
        sample.niceness = 0;
        sample.realTime = true;
        QCOMPARE(DetailsModel::priority(sample), DetailsModel::RealTime);
    }

    void services()
    {
        ServicesModel model;
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        const Service network{u"network.service"_s, false, u"The network"_s, u"system.slice"_s, u"/usr/lib/network.service"_s, Service::Running, false};
        const Service desktop{u"desktop.service"_s, true, u"The desktop"_s, u"session.slice"_s, {}, Service::Running, false};
        const Service same{u"network.service"_s, true, u"Of the user"_s, u"app.slice"_s, {}, Service::Stopped, false};
        const Service masked{u"masked.service"_s, false, {}, u"system.slice"_s, {}, Service::Stopped, true};
        const Service broken{u"broken.service"_s, false, {}, u"system.slice"_s, {}, Service::Failed, false};
        model.setServices({network, desktop, same, masked, broken});
        model.setSnapshot(typical());
        QCOMPARE(column(model, "name"), QStringList({u"broken"_s, u"desktop"_s, u"masked"_s, u"network"_s, u"network"_s}));
        QCOMPARE(column(model, "group"), QStringList({u"system"_s, u"session (user)"_s, u"system"_s, u"system"_s, u"app (user)"_s}));
        QCOMPARE(column(model, "pid"), QStringList({QString(), QString(), QString(), u"40"_s, QString()}));
        QCOMPARE(column(model, "status"), QStringList({u"Failed"_s, u"Running"_s, u"Stopped"_s, u"Running"_s, u"Stopped"_s}));

        const auto can = [&model](const QString &key) {
            model.select(key);
            const QVariantMap chosen = model.selection();
            return QString(chosen[u"canStart"_s].toBool() ? u"start "_s : QString()) + (chosen[u"canStop"_s].toBool() ? u"stop "_s : QString())
                + (chosen[u"critical"_s].toBool() ? u"critical"_s : QString());
        };
        QCOMPARE(can(u"system:network.service"_s), u"stop "_s);
        QCOMPARE(can(u"user:network.service"_s), u"start "_s);
        QCOMPARE(can(u"user:desktop.service"_s), u"stop critical"_s);
        QCOMPARE(can(u"system:masked.service"_s), QString());
        QCOMPARE(can(u"system:broken.service"_s), u"start "_s);
        QCOMPARE(can(u"system:nothing.service"_s), QString());

        model.setFilter(u"40"_s);
        QCOMPARE(column(model, "name"), QStringList{u"network"_s});
    }

    void families_data()
    {
        QTest::addColumn<QString>("unit");
        QTest::addColumn<QString>("family");
        QTest::newRow("plain") << u"NetworkManager.service"_s << u"NetworkManager"_s;
        QTest::newRow("instance") << u"getty@tty1.service"_s << u"getty"_s;
        QTest::newRow("container") << u"libpod-1a2b3c4d5e6f.scope"_s << u"libpod"_s;
        QTest::newRow("numbers") << u"run-p1234-i5678.scope"_s << u"run"_s;
        QTest::newRow("words") << u"plasma-kwin_wayland.service"_s << u"plasma-kwin_wayland"_s;
        QTest::newRow("a word that could be a number") << u"systemd-facade.service"_s << u"systemd-facade"_s;
        QTest::newRow("only a number") << u"1234.scope"_s << u"1234"_s;
    }
    void families()
    {
        QFETCH(QString, unit);
        QTEST(HistoryModel::family(unit), "family");
    }

    void history()
    {
        const FakeFiles files;
        const QString manager = u"/user.slice/user-%1.slice/user@%1.service/"_s.arg(getuid());
        const QString editor = manager + u"app.slice/app-org.example.editor-2.scope"_s;
        const auto spend = [&files](const QString &unit, int seconds) {
            files.write(u"sys/fs/cgroup"_s + unit + u"/cpu.stat"_s, "usage_usec " + QByteArray::number(seconds) + "000000\nuser_usec 1\n");
        };
        spend(editor, 100);
        spend(u"/system.slice/network.service"_s, 7);
        const qint64 start = QDateTime::currentMSecsSinceEpoch() * 1000 - 3600'000'000LL;
        QList<UsageRecord> written{
            {u"app-org.example.editor-1.scope"_s, true, 20'000, start + 1},
            {u"app-org.example.gone@3.service"_s, true, 5'000, start + 2},
            {u"libpod-1a2b3c4d5e6f.scope"_s, true, 1'000, start + 3},
            {u"libpod-9a8b7c6d5e4f.scope"_s, true, 2'000, start + 4},
            {u"app.slice"_s, true, 999'000, start + 5}, // has the others inside
        };
        const HistoryModel::Places places{
            [&written, start](qint64 after) {
                UsageJournal::Result result{{}, start};
                std::ranges::copy_if(written, std::back_inserter(result.records), [after](const UsageRecord &record) {
                    return record.ended > after;
                });
                return result;
            },
            files.path(u"history"_s),
            files.path(u"sys"_s),
        };
        const auto snapshot = [&](bool open, qint64 bytes) {
            auto result = std::make_shared<Snapshot>();
            result->units[u"/system.slice/network.service"_s];
            if (open) {
                result->units[editor];
                ProcessSample sample = process(20, 1, u"editor"_s, editor);
                sample.networkBytes = bytes;
                result->processes = {sample};
            }
            return result;
        };
        const auto row = [](const HistoryModel &model, const QString &name) -> QStringList {
            for (int i = 0; i < model.rowCount(); ++i) {
                const QModelIndex index = model.index(i);
                if (index.data(HistoryModel::NameRole) == name) {
                    return {index.data(HistoryModel::CpuTimeRole).toString(), index.data(HistoryModel::NetworkRole).toString()};
                }
            }
            return {};
        };
        const FakeCatalog catalog;
        {
            HistoryModel model(places, &catalog);
            const QAbstractItemModelTester tester(&model);
            // The first part while nobody was looking, when only the network is known.
            auto brief = std::make_shared<Snapshot>();
            brief->brief = true;
            brief->processes = {process(20, 1, {}, editor)};
            brief->processes[0].networkBytes = 2 * 1024 * 1024;
            model.setSnapshot(brief);
            QCOMPARE(model.rowCount(), 0);
            model.setSnapshot(snapshot(true, 3 * 1024 * 1024));
            // What ended and what is still open, together. Nothing that is not an application.
            QTRY_COMPARE(row(model, u"Editor"_s).value(0), u"0:02:00"_s);
            QCOMPARE(row(model, u"Editor"_s).value(1), u"5.0 MB"_s);
            QCOMPARE(model.rowCount(), 1);
            QCOMPARE(model.since(), QDateTime::fromMSecsSinceEpoch(start / 1000).date());

            model.setAllProcesses(true);
            QCOMPARE(model.rowCount(), 4);
            QCOMPARE(row(model, u"libpod"_s).value(0), u"0:00:03"_s);
            QCOMPARE(row(model, u"The network"_s).value(0), u"0:00:07"_s);
            QCOMPARE(row(model, u"org.example.gone"_s).value(0), u"0:00:05"_s);
            model.setSort(HistoryModel::CpuTime, true);
            QCOMPARE(model.index(0).data(HistoryModel::NameRole).toString(), u"Editor"_s);
            model.setAllProcesses(false);

            // It closes, and systemd takes a while to say it: it cannot be missing nor counted twice.
            files.remove(u"sys/fs/cgroup"_s + editor);
            model.setSnapshot(snapshot(false, 0));
            QCOMPARE(row(model, u"Editor"_s).value(0), u"0:02:00"_s);
            QTest::qWait(50);
            QCOMPARE(row(model, u"Editor"_s).value(0), u"0:02:00"_s);
            written.append({u"app-org.example.editor-2.scope"_s, true, 101'000, start + 10});
            model.setSnapshot(snapshot(false, 0));
            QTRY_COMPARE(row(model, u"Editor"_s).value(0), u"0:02:01"_s);

            // Another one with the same name, which has 100 seconds when the history is cleared.
            spend(editor, 100);
            model.setSnapshot(snapshot(true, 0));
            model.clear();
            QCOMPARE(row(model, u"Editor"_s), (QStringList{u"0:00:00"_s, u"0 MB"_s}));
            spend(editor, 130);
            model.setSnapshot(snapshot(true, 1024 * 1024));
            QCOMPARE(row(model, u"Editor"_s), (QStringList{u"0:00:30"_s, u"1.0 MB"_s}));
        }
        // Later: what was deleted does not come back, even if it is still in the journal.
        HistoryModel model(places, &catalog);
        model.setSnapshot(snapshot(true, 1024 * 1024));
        QCOMPARE(row(model, u"Editor"_s), (QStringList{u"0:00:30"_s, u"2.0 MB"_s}));
        QCOMPARE(model.since(), QDate::currentDate());
        QTest::qWait(50);
        const qint64 later = QDateTime::currentMSecsSinceEpoch() * 1000;
        written.append({u"app-org.example.editor-2.scope"_s, true, 140'000, later});
        files.remove(u"sys/fs/cgroup"_s + editor);
        model.setSnapshot(snapshot(false, 0));
        QTRY_COMPARE(row(model, u"Editor"_s).value(0), u"0:00:40"_s);
    }

    void startup()
    {
        const FakeFiles user;
        const FakeFiles system;
        const auto write = [](const FakeFiles &folder, const QString &id, const QByteArray &more = {}) {
            folder.write(u"autostart/"_s + id + ".desktop"_L1, "[Desktop Entry]\nType=Application\nName=" + id.toUtf8() + "\nExec=true\n" + more);
        };
        write(system, u"slow"_s);
        write(system, u"quick"_s);
        write(system, u"new"_s);
        write(system, u"off"_s, "Hidden=true\n");
        write(user, u"org.example.editor"_s);
        user.write(u"measures"_s,
                   "Id=app-slow@autostart.service\nCPUUsageNSec=1200000000\n\nId=app-quick@autostart.service\nCPUUsageNSec=5000000\n\n"
                   "Id=app-org.example.editor@autostart.service\nCPUUsageNSec=300000000\n");
        StartupModel model(Startup(user.path(), {system.path()}, user.path(u"aegis"_s), user.path(u"measures"_s)), &m_catalog, nullptr);
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        model.setSnapshot(typical());
        QCOMPARE(column(model, "name"), QStringList({u"new"_s, u"off"_s, u"org.example.editor"_s, u"quick"_s, u"slow"_s}));
        QCOMPARE(column(model, "impact"), QStringList({u"Not measured"_s, u"None"_s, u"Medium"_s, u"Low"_s, u"High"_s}));
        QCOMPARE(column(model, "status")[1], u"Disabled"_s);
        QCOMPARE(cell(model, u"org.example.editor"_s, "icon"), u"editor"_s);
        QCOMPARE(cell(model, u"org.example.editor"_s, "running"), u"Running"_s);
        QCOMPARE(cell(model, u"org.example.editor"_s, "type"), u"This user"_s);
        QCOMPARE(cell(model, u"slow"_s, "running"), QString());
        QCOMPARE(cell(model, u"slow"_s, "cpu"), u"1,200 ms"_s);
        model.sortBy(StartupModel::Impact);
        QCOMPARE(column(model, "name").first(), u"slow"_s);

        model.select(u"slow"_s);
        QVERIFY(model.selection()[u"enabled"_s].toBool());
        model.setEnabled(u"slow"_s, false);
        QVERIFY(!model.selection()[u"enabled"_s].toBool());
        QCOMPARE(cell(model, u"slow"_s, "impact"), u"None"_s);
        QSignalSpy failed(&model, &StartupModel::failed);
        model.setEnabled(u"nothing"_s, true);
        QCOMPARE(failed.size(), 1);

        // Somebody else, such as PlasmaCenter, adds one.
        write(user, u"added"_s);
        QTRY_VERIFY(column(model, "name").contains(u"added"_s));
        model.select(u"added"_s);
        QVERIFY(model.selection()[u"removable"_s].toBool());

        // From here, it is left selected.
        model.add({{}, u"mine"_s, u"true"_s, {}});
        QCOMPARE(model.selection()[u"name"_s].toString(), u"mine"_s);
        // The wastebasket needs it, and a container may not have it.
        QVERIFY(QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)));
        model.remove(u"mine"_s);
        QVERIFY(!column(model, "name").contains(u"mine"_s));
        QCOMPARE(failed.size(), 1);

        // Aegis measures while they open, and it is seen when it finishes.
        QCOMPARE(cell(model, u"quick"_s, "time"), QString());
        const QByteArray now = QByteArray::number(QDateTime::currentSecsSinceEpoch());
        user.write(u"aegis"_s,
                   "{\"version\": 1, \"apps\": {\"quick\": {\"measured\": " + now
                       + ", \"cpu_ms\": 20, \"disk_bytes\": 4194304, \"ready_ms\": 1540}, \"new\": {\"measured\": " + now
                       + ", \"cpu_ms\": 59000, \"disk_bytes\": 0, \"ready_ms\": 60000}, \"added\": {\"measured\": " + now
                       + ", \"cpu_ms\": 3, \"disk_bytes\": 400000, \"ready_ms\": 4}}}");
        QTRY_COMPARE(cell(model, u"quick"_s, "time"), u"1.5 s"_s);
        QCOMPARE(cell(model, u"quick"_s, "impact"), u"High"_s); // for its disk
        QCOMPARE(cell(model, u"quick"_s, "disk"), u"4.0 MB"_s);
        QCOMPARE(cell(model, u"new"_s, "time"), u"More than 1 min"_s);
        QCOMPARE(cell(model, u"added"_s, "time"), u"0.1 s"_s);
        QCOMPARE(cell(model, u"added"_s, "impact"), u"Medium"_s);
        model.sortBy(StartupModel::Time);
        QCOMPARE(column(model, "name").first(), u"new"_s);
    }

private:
    static QList<int> pids(const QVariant &processes)
    {
        QList<int> result;
        for (const QVariant &process : processes.toList()) {
            result << process.toMap()[u"pid"_s].toInt();
        }
        return result;
    }
    FakeCatalog m_catalog;
};

QTEST_GUILESS_MAIN(TablesTest)
#include "tablestest.moc"
