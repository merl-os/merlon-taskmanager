#include "processmodel.h"

#include <QAbstractItemModelTester>
#include <QLocale>
#include <QRandomGenerator>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

namespace
{
const QString s_user = u"/user.slice/user-1000.slice/user@1000.service"_s;
const QString s_terminal = s_user + u"/app.slice/app-org.example.terminal-1.scope"_s;
const QString s_browser = s_user + u"/app.slice/app-org.example.browser-2.scope"_s;

class FakeCatalog : public AppCatalog
{
public:
    std::optional<App> app(const QString &id) const override
    {
        static const QHash<QString, App> apps{
            {u"org.example.terminal"_s, {u"org.example.terminal"_s, u"Terminal"_s, u"terminal"_s, false}},
            {u"org.example.browser"_s, {u"org.example.browser"_s, u"Browser"_s, u"browser"_s, false}},
            {u"org.example.editor"_s, {u"org.example.editor"_s, u"Editor"_s, u"editor"_s, false}},
            {u"org.example.agent"_s, {u"org.example.agent"_s, u"Agent"_s, QString(), true}},
        };
        const auto found = apps.constFind(id);
        return found == apps.cend() ? std::nullopt : std::optional(*found);
    }
    QString description(const QString &unit, bool ofUser) const override
    {
        return unit == "network.service"_L1 && !ofUser ? u"The network"_s : QString();
    }
    QString user(uint uid) const override
    {
        return uid == 0 ? u"root"_s : u"someone"_s;
    }
};
}

class ProcessModelTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QLocale::setDefault(QLocale::c());
    }

    void sections()
    {
        ProcessModel model(&m_catalog);
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        model.setWindows({{10, {{u"~"_s, u"org.example.terminal"_s}}}}, true);
        model.setSnapshot(typical());
        QCOMPARE(names(model),
                 QStringList({u"[Apps 1]"_s,
                              u"Terminal 2"_s,
                              u"[Background processes 2]"_s,
                              u"Agent"_s,
                              u"Browser 2"_s,
                              u"[System processes 3]"_s,
                              u"desktop"_s,
                              u"System kernel"_s,
                              u"The network"_s}));

        // Without a list of windows, an application is what looks like one.
        model.setWindows({}, false);
        QCOMPARE(names(model).first(3), QStringList({u"[Apps 2]"_s, u"Browser 2"_s, u"Terminal 2"_s}));

        model.setGroupedByType(false);
        QCOMPARE(names(model).size(), 6);
        QVERIFY(!names(model).first().startsWith(u'['));
    }

    void icons()
    {
        ProcessModel model(&m_catalog);
        model.setSnapshot(typical());
        QCOMPARE(at(model, u"Terminal"_s, ProcessModel::IconRole), u"terminal"_s);
        QCOMPARE(at(model, u"Terminal"_s, ProcessModel::ServiceRole), false);
        QCOMPARE(at(model, u"The network"_s, ProcessModel::IconRole), QString());
        QCOMPARE(at(model, u"The network"_s, ProcessModel::ServiceRole), true);
    }

    /** What is started from a terminal is not part of it if it has its own windows. */
    void startedFromAnother()
    {
        auto snapshot = typical();
        snapshot->processes << process(30, 11, u"editor"_s, s_terminal) << process(31, 30, u"helper"_s, s_terminal) << process(32, 11, u"other"_s, s_terminal);
        ProcessModel model(&m_catalog);
        model.setWindows({{10, {{u"~"_s, u"org.example.terminal"_s}}}, {30, {{u"file.txt"_s, u"org.example.editor.desktop"_s}}}}, true);
        model.setSnapshot(snapshot);
        QCOMPARE(names(model).first(3), QStringList({u"[Apps 2]"_s, u"Editor 2"_s, u"Terminal 3"_s}));

        // It cannot be slowed down on its own: the group is that of the terminal.
        select(model, u"Editor"_s);
        QVERIFY(!model.selection()[u"canPrioritize"_s].toBool());
        QCOMPARE(model.selection()[u"pids"_s].toList().size(), 2);
        select(model, u"Terminal"_s);
        QVERIFY(model.selection()[u"canPrioritize"_s].toBool());
        QCOMPARE(model.selection()[u"units"_s].toStringList(), QStringList{u"app-org.example.terminal-1.scope"_s});
    }

    /** It could happen if a pid is used again while reading. */
    void parentsInCircle()
    {
        auto snapshot = std::make_shared<Snapshot>();
        snapshot->processes << process(50, 51, u"a"_s, s_terminal) << process(51, 50, u"b"_s, s_terminal) << process(52, 52, u"c"_s, s_terminal);
        ProcessModel model(&m_catalog);
        model.setSnapshot(snapshot);
        QCOMPARE(model.rowCount(), 2);
    }

    void figures()
    {
        auto snapshot = typical();
        snapshot->memory.total = 1000 << 20;
        snapshot->memory.available = 250 << 20;
        snapshot->cpu.load.total = 0.42;
        ProcessModel model(&m_catalog);
        QSignalSpy units(&model, &ProcessModel::unitsChanged);
        model.setSnapshot(snapshot);
        QCOMPARE(at(model, u"Browser"_s, ProcessModel::CpuRole), u"30.0%"_s);
        QCOMPARE(at(model, u"Browser"_s, ProcessModel::MemoryRole), u"300.0 MB"_s);
        QCOMPARE(at(model, u"Browser"_s, ProcessModel::DiskRole), u"2.0 MB/s"_s);
        QVERIFY(at(model, u"Browser"_s, ProcessModel::CpuHeatRole).toDouble() > at(model, u"Terminal"_s, ProcessModel::CpuHeatRole).toDouble());
        QCOMPARE(at(model, u"Browser"_s, ProcessModel::NetworkRole), u"8.0 Mbps"_s);
        model.setMemoryAsPercent(true);
        QCOMPARE(units.size(), 1);
        QCOMPARE(at(model, u"Browser"_s, ProcessModel::MemoryRole), u"30.0%"_s);
        QCOMPARE(model.totals()[u"cpu"_s], u"42%"_s);
        QCOMPARE(model.totals()[u"memory"_s], u"75%"_s);
        // Of others', from their control group; if that cannot be known either, it is not zero.
        QCOMPARE(at(model, u"The network"_s, ProcessModel::DiskRole), u"4.0 MB/s"_s);
        QCOMPARE(at(model, u"System kernel"_s, ProcessModel::DiskRole), u"0 MB/s"_s);
    }

    void states()
    {
        auto snapshot = typical();
        snapshot->units[s_browser].weight = 0;
        for (ProcessSample &process : snapshot->processes) {
            process.stopped = process.cgroup == s_terminal;
        }
        ProcessModel model(&m_catalog);
        model.setSnapshot(snapshot);
        QCOMPARE(at(model, u"Browser"_s, ProcessModel::StateRole), ProcessModel::Running);
        QCOMPARE(at(model, u"Browser"_s, ProcessModel::StatusRole), u"Lowest priority"_s);
        QCOMPARE(at(model, u"Terminal"_s, ProcessModel::StatusRole), u"Suspended"_s);
        QCOMPARE(at(model, u"The network"_s, ProcessModel::StatusRole), QString());
        QCOMPARE(at(model, u"Terminal"_s, ProcessModel::StateRole), ProcessModel::Suspended);
        QCOMPARE(at(model, u"The network"_s, ProcessModel::StateRole), ProcessModel::Running);
        select(model, u"Browser"_s);
        QCOMPARE(model.selection()[u"priority"_s], int(DetailsModel::Idle));
    }

    void priorities()
    {
        auto snapshot = typical();
        const QString another = s_user + u"/app.slice/app-org.example.browser-3.scope"_s;
        snapshot->processes << process(29, 1, u"browser"_s, another);
        snapshot->units[s_browser].weight = 1000;
        snapshot->units[another].weight = 1000;
        ProcessModel model(&m_catalog);
        model.setSnapshot(snapshot);
        select(model, u"Browser"_s);
        QCOMPARE(model.selection()[u"units"_s].toStringList().size(), 2);
        QCOMPARE(model.selection()[u"priority"_s], int(DetailsModel::High));
        QCOMPARE(at(model, u"Browser"_s, ProcessModel::StatusRole), u"High priority"_s);
        select(model, u"Terminal"_s);
        QCOMPARE(model.selection()[u"priority"_s], int(DetailsModel::Normal)); // unknown

        // One that was opened afterwards does not have it.
        auto later = std::make_shared<Snapshot>(*snapshot);
        later->units[another].weight = 100;
        model.setSnapshot(later);
        select(model, u"Browser"_s);
        QCOMPARE(model.selection()[u"priority"_s], -1);
        QCOMPARE(at(model, u"Browser"_s, ProcessModel::StatusRole), QString());
        QVERIFY(model.selection()[u"canPrioritize"_s].toBool());
    }

    void sorting()
    {
        ProcessModel model(&m_catalog);
        model.setSnapshot(typical());
        QSignalSpy changed(&model, &ProcessModel::sortChanged);
        QVERIFY(names(model).indexOf(u"Browser 2"_s) < names(model).indexOf(u"Terminal 2"_s));
        model.sortBy(ProcessModel::Name);
        QVERIFY(model.sortDescending());
        QVERIFY(names(model).indexOf(u"Browser 2"_s) > names(model).indexOf(u"Terminal 2"_s));
        QVERIFY(names(model).first().startsWith("[Apps"_L1)); // the sections stay where they are
        // For the figures, what uses the most comes first.
        model.sortBy(ProcessModel::Memory);
        QCOMPARE(model.sortColumn(), ProcessModel::Memory);
        QVERIFY(model.sortDescending());
        QCOMPARE(names(model)[1], u"Browser 2"_s);
        QCOMPARE(changed.size(), 2);
    }

    void searching()
    {
        ProcessModel model(&m_catalog);
        model.setSnapshot(typical());
        model.setFilter(u"BROW"_s);
        QCOMPARE(names(model), QStringList({u"[Apps 1]"_s, u"Browser 2"_s}));
        model.setFilter(u"21"_s); // the pid of one inside
        QCOMPARE(names(model), QStringList({u"[Apps 1]"_s, u"Browser 2"_s}));
        model.setFilter(u"nothing at all"_s);
        QCOMPARE(model.rowCount(), 0);
        model.setFilter({});
        QCOMPARE(names(model).size(), 9);
    }

    void expanding()
    {
        ProcessModel model(&m_catalog);
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        model.setWindows({{20, {{u"A page"_s, u"org.example.browser"_s}}}, {60, {{u"Its window"_s, u"org.example.agent"_s}}}}, true);
        model.setSnapshot(typical());
        const int before = model.rowCount();
        model.toggle(key(model, u"Browser"_s));
        QCOMPARE(model.rowCount(), before + 2);
        QCOMPARE(at(model, u"Browser"_s, ProcessModel::ExpandedRole), true);
        QVERIFY(names(model).contains("browser (Tab or window)"_L1));
        QCOMPARE(at(model, u"browser (Tab or window)"_s, ProcessModel::IconRole), u"browser"_s);
        model.toggle(key(model, u"Browser"_s));
        QCOMPARE(model.rowCount(), before);
        // With a single process, what is inside are its windows.
        model.toggle(key(model, u"Agent"_s));
        QVERIFY(names(model).contains("Its window"_L1));
        // The kernel has nothing to show.
        QCOMPARE(at(model, u"System kernel"_s, ProcessModel::ExpandableRole), false);
        model.expandAll();
        QVERIFY(model.rowCount() > before + 3);
        model.collapseAll();
        QCOMPARE(model.rowCount(), before);
    }

    void selecting()
    {
        ProcessModel model(&m_catalog);
        model.setSnapshot(typical());
        QVERIFY(model.selection().isEmpty());
        model.selectNext(1); // the first one that is not a header
        QCOMPARE(model.selection()[u"name"_s], u"Browser"_s);
        QCOMPARE(model.selection()[u"processes"_s].toList().size(), 2);
        QCOMPARE(model.selection()[u"processes"_s].toList()[0].toMap()[u"startTime"_s].toULongLong(), 20000);
        QVERIFY(!model.selection()[u"critical"_s].toBool());
        model.selectNext(-1);
        QCOMPARE(model.selectedRow(), 1);

        select(model, u"The network"_s);
        QVERIFY(model.selection()[u"critical"_s].toBool());
        QVERIFY(!model.selection()[u"canPrioritize"_s].toBool());
        select(model, u"System kernel"_s);
        QVERIFY(!model.selection()[u"canEnd"_s].toBool());
        QVERIFY(model.selection()[u"processes"_s].toList().isEmpty());

        // Only one process of the group.
        model.setExpanded(key(model, u"Browser"_s), true);
        select(model, u"browser (Tab or window)"_s);
        QCOMPARE(model.selection()[u"pids"_s].toList(), QVariantList{21});
        QVERIFY(!model.selection()[u"canPrioritize"_s].toBool());

        // When it ends, nothing is selected in its place.
        auto later = typical();
        later->processes.removeIf([](const ProcessSample &process) {
            return process.pid == 21;
        });
        model.setSnapshot(later);
        QVERIFY(model.selectedKey().isEmpty());
        QVERIFY(model.selection().isEmpty());
    }

    void users()
    {
        auto snapshot = typical();
        snapshot->users << UserSample{1000, u"someone"_s, u"Some One"_s, u"/a/picture"_s, u"3"_s, true} << UserSample{1001, u"other"_s, {}, {}, u"5"_s, false};
        ProcessModel model(&m_catalog, ProcessModel::ByUser);
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        model.setSnapshot(snapshot);
        // Not those of the system, and with its name if they did not give another one.
        QCOMPARE(names(model), QStringList({u"other"_s, u"Some One 6"_s}));
        QCOMPARE(at(model, u"Some One"_s, ProcessModel::KindRole), ProcessModel::UserRow);
        QCOMPARE(at(model, u"Some One"_s, ProcessModel::IconRole), u"/a/picture"_s);
        QCOMPARE(at(model, u"Some One"_s, ProcessModel::MemoryRole), u"300.0 MB"_s);
        QCOMPARE(at(model, u"Some One"_s, ProcessModel::StatusRole), QString());
        QCOMPARE(at(model, u"other"_s, ProcessModel::StatusRole), u"Disconnected"_s);
        QCOMPARE(at(model, u"other"_s, ProcessModel::ExpandableRole), false);

        select(model, u"Some One"_s);
        QCOMPARE(model.selection()[u"session"_s], u"3"_s);
        QVERIFY(model.selection()[u"canDisconnect"_s].toBool());
        QVERIFY(!model.selection()[u"canEnd"_s].toBool());
        QVERIFY(!model.selection()[u"processes"_s].isValid());

        model.toggle(key(model, u"Some One"_s));
        QCOMPARE(names(model), QStringList({u"other"_s, u"Some One 6"_s, u"Agent"_s, u"Browser 2"_s, u"desktop"_s, u"Terminal 2"_s}));
        QCOMPARE(at(model, u"Browser"_s, ProcessModel::InsideRole), true);
        QCOMPARE(at(model, u"Browser"_s, ProcessModel::ExpandableRole), false);
        select(model, u"Browser"_s);
        QCOMPARE(model.selection()[u"pids"_s].toList().size(), 2);
        QCOMPARE(model.selection()[u"pid"_s], 20);

        // What is looked for is shown, wherever it is.
        model.collapseAll();
        model.setFilter(u"brow"_s);
        QCOMPARE(names(model), QStringList({u"Some One 6"_s, u"Browser 2"_s}));
        model.setFilter({});
        QCOMPARE(model.rowCount(), 2);
    }

    /** While nobody sees it, it does nothing; when it is shown, it is up to date. */
    void inactive()
    {
        ProcessModel model(&m_catalog);
        model.setActive(false);
        QSignalSpy updated(&model, &ProcessModel::updated);
        model.setSnapshot(typical());
        model.setSort(ProcessModel::Memory, true);
        model.select(u"app:1000:org.example.browser"_s);
        QCOMPARE(model.rowCount(), 0);
        QCOMPARE(updated.size(), 0);
        model.setActive(true);
        QCOMPARE(updated.size(), 1);
        QCOMPARE(names(model)[1], u"Browser 2"_s);
        QCOMPARE(model.selectedRow(), 1);
        model.setActive(false);
        model.setActive(true);
        QCOMPARE(updated.size(), 1);
    }

    void frozen()
    {
        ProcessModel model(&m_catalog);
        model.setSnapshot(typical());
        const QStringList before = names(model);
        model.setFrozen(true);
        auto later = typical();
        later->processes.removeFirst();
        later->processes << process(99, 1, u"new"_s, u"/system.slice/new.service"_s);
        model.setSnapshot(later);
        QCOMPARE(names(model), before);
        model.setFrozen(false);
        QVERIFY(names(model).contains(u"new"_s));
    }

    /** Whatever changes from one reading to the next, the view gets the right news. */
    void manyChanges()
    {
        ProcessModel model(&m_catalog);
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        // What a view that only listens to the signals believes there is.
        QStringList mirror;
        const auto keyAt = [&model](int row) {
            return model.index(row).data(ProcessModel::KeyRole).toString();
        };
        connect(&model, &QAbstractItemModel::rowsInserted, this, [&](const QModelIndex &, int first, int last) {
            for (int i = first; i <= last; ++i) {
                mirror.insert(i, keyAt(i));
            }
        });
        connect(&model, &QAbstractItemModel::rowsRemoved, this, [&](const QModelIndex &, int first, int last) {
            mirror.remove(first, last - first + 1);
        });
        connect(&model, &QAbstractItemModel::rowsMoved, this, [&](const QModelIndex &, int from, int, const QModelIndex &, int to) {
            mirror.move(from, to);
        });
        QRandomGenerator random(7);
        model.setSort(ProcessModel::Cpu, true);
        for (int round = 0; round < 150; ++round) {
            auto snapshot = std::make_shared<Snapshot>();
            for (int pid = 1; pid < 40; ++pid) {
                if (random.bounded(4) > 0) {
                    const QString unit = u"/system.slice/%1.service"_s.arg(pid / 3);
                    ProcessSample sample = process(pid, 0, u"p%1"_s.arg(pid), pid % 7 == 0 ? s_browser : unit);
                    sample.cpu = random.bounded(5) / 10.0;
                    snapshot->processes << sample;
                }
            }
            model.setSnapshot(snapshot);
            if (round % 10 == 0) {
                model.expandAll();
            } else if (round % 10 == 5) {
                model.collapseAll();
            }
            QStringList real;
            for (int i = 0; i < model.rowCount(); ++i) {
                real << keyAt(i);
            }
            QCOMPARE(mirror, real);
            QCOMPARE(QSet(real.cbegin(), real.cend()).size(), real.size());
        }
    }

private:
    static ProcessSample process(qint64 pid, qint64 parent, const QString &name, const QString &cgroup)
    {
        ProcessSample sample;
        sample.pid = pid;
        sample.parent = parent;
        sample.uid = cgroup.startsWith(s_user) ? 1000 : 0;
        sample.startTime = pid * 1000;
        sample.name = name;
        sample.command = name;
        sample.cgroup = cgroup;
        sample.threads = 1;
        return sample;
    }
    static std::shared_ptr<Snapshot> typical()
    {
        auto snapshot = std::make_shared<Snapshot>();
        ProcessSample kernel = process(2, 0, u"kthreadd"_s, {});
        kernel.kernel = true;
        ProcessSample page = process(21, 20, u"browser"_s, s_browser);
        page.command = u"/opt/browser --type=renderer --lang=es"_s;
        page.memory = 200 << 20;
        page.cpu = 0.2;
        page.disk = 2 << 20;
        page.network = 1e6;
        ProcessSample browser = process(20, 1, u"browser"_s, s_browser);
        browser.memory = 100 << 20;
        browser.cpu = 0.1;
        browser.disk = 0;
        snapshot->processes << process(10, 1, u"terminal"_s, s_terminal) << process(11, 10, u"bash"_s, s_terminal) << browser << page << kernel
                            << process(40, 1, u"networkd"_s, u"/system.slice/network.service"_s)
                            << process(60, 1, u"agent"_s, s_user + u"/app.slice/app-org.example.agent@autostart.service"_s)
                            << process(70, 1, u"desktop"_s, s_user + u"/session.slice/desktop.service"_s);
        snapshot->units[u"/system.slice/network.service"_s].disk = 4 << 20;
        return snapshot;
    }
    /** "[Title count]" for the headers and "name count" for the rest. */
    static QStringList names(const ProcessModel &model)
    {
        QStringList result;
        for (int i = 0; i < model.rowCount(); ++i) {
            const QModelIndex index = model.index(i);
            const int count = index.data(ProcessModel::CountRole).toInt();
            QString name = index.data(ProcessModel::NameRole).toString();
            name += count > 0 ? u' ' + QString::number(count) : QString();
            result << (index.data(ProcessModel::KindRole) == ProcessModel::SectionRow ? u'[' + name + u']' : name);
        }
        return result;
    }
    static QVariant at(const ProcessModel &model, const QString &name, int role)
    {
        for (int i = 0; i < model.rowCount(); ++i) {
            if (model.index(i).data(ProcessModel::NameRole) == name) {
                return model.index(i).data(role);
            }
        }
        return u"there is no “%1”"_s.arg(name);
    }
    static QString key(const ProcessModel &model, const QString &name)
    {
        return at(model, name, ProcessModel::KeyRole).toString();
    }
    static void select(ProcessModel &model, const QString &name)
    {
        model.select(key(model, name));
        QCOMPARE(model.selection()[u"name"_s].toString(), name);
    }

    FakeCatalog m_catalog;
};

QTEST_GUILESS_MAIN(ProcessModelTest)
#include "processmodeltest.moc"
