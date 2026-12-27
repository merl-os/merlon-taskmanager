#include "controlgroup.h"
#include "fakefiles.h"
#include "files.h"
#include "keptfile.h"
#include "networkusage.h"
#include "packages.h"
#include "processreader.h"
#include "services.h"
#include "startup.h"
#include "systemreader.h"
#include "text.h"

#include <QDirIterator>
#include <QLocale>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

#include <fcntl.h>
#include <sys/resource.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

class ReadersTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    }

    void controlGroup_data()
    {
        QTest::addColumn<QString>("path");
        QTest::addColumn<int>("manager");
        QTest::addColumn<QString>("slice");
        QTest::addColumn<QString>("unit");
        QTest::addColumn<QString>("application");
        QTest::addColumn<bool>("autostarted");
        const QString user = u"/user.slice/user-1000.slice/user@1000.service"_s;
        QTest::newRow("kernel") << QString() << int(ControlGroup::None) << QString() << QString() << QString() << false;
        QTest::newRow("service") << u"/system.slice/NetworkManager.service"_s << int(ControlGroup::System) << u"system.slice"_s << u"NetworkManager.service"_s
                                 << QString() << false;
        QTest::newRow("session") << u"/user.slice/user-1000.slice/session-3.scope"_s << int(ControlGroup::System) << u"user-1000.slice"_s
                                 << u"session-3.scope"_s << QString() << false;
        QTest::newRow("part of the desktop") << user + u"/session.slice/plasma-plasmashell.service"_s << int(ControlGroup::User) << u"session.slice"_s
                                             << u"plasma-plasmashell.service"_s << QString() << false;
        QTest::newRow("application") << user + u"/app.slice/app-org.kde.konsole-4242.scope/tab(1).scope"_s << int(ControlGroup::User) << u"app.slice"_s
                                     << u"app-org.kde.konsole-4242.scope"_s << u"org.kde.konsole"_s << false;
        QTest::newRow("with launcher") << user + u"/app.slice/app-flatpak-org.telegram.desktop-77.scope"_s << int(ControlGroup::User) << u"app.slice"_s
                                       << u"app-flatpak-org.telegram.desktop-77.scope"_s << u"org.telegram.desktop"_s << false;
        QTest::newRow("escaped") << user + uR"(/app.slice/app-geoclue\x2ddemo\x2dagent@autostart.service)"_s << int(ControlGroup::User) << u"app.slice"_s
                                 << uR"(app-geoclue\x2ddemo\x2dagent@autostart.service)"_s << u"geoclue-demo-agent"_s << true;
        QTest::newRow("started by another one") << user + u"/app.slice/dbus-:1.5-org.kde.kwalletd6@0.service"_s << int(ControlGroup::User) << u"app.slice"_s
                                                << u"dbus-:1.5-org.kde.kwalletd6@0.service"_s << u"org.kde.kwalletd6"_s << true;
    }
    void controlGroup()
    {
        QFETCH(QString, path);
        const ControlGroup group = ControlGroup::parse(path);
        QTEST(int(group.manager), "manager");
        QTEST(group.slice, "slice");
        QTEST(group.unit, "unit");
        QTEST(group.application, "application");
        QTEST(group.autostarted, "autostarted");
        QCOMPARE(group.uid, group.manager == ControlGroup::User ? 1000u : 0u);
    }

    void figures()
    {
        QCOMPARE(Text::percent(0), u"0%"_s);
        QCOMPARE(Text::percent(0.0004, 1), u"0%"_s);
        QCOMPARE(Text::percent(0.0236, 1), u"2.4%"_s);
        QCOMPARE(Text::megabytes(0), u"0 MB"_s);
        QCOMPARE(Text::megabytes(69520589), u"66.3 MB"_s);
        QCOMPARE(Text::diskRate(100), u"0 MB/s"_s);
        QCOMPARE(Text::networkRate(125000), u"1.0 Mbps"_s);
        QCOMPARE(Text::size(33543045120), u"31.2 GB"_s);
        QCOMPARE(Text::rate(8192), u"8.0 KB/s"_s);
        QCOMPARE(Text::bitRate(1000), u"8.0 Kbps"_s);
        QCOMPARE(Text::bitRates(1500000, 50000), std::pair(u"12.0"_s, u"0.4 Mbps"_s));
        QCOMPARE(Text::bitRates(0, 0), std::pair(u"0"_s, u"0 Kbps"_s));
        QCOMPARE(Text::shortPercent(0.004), u"00"_s);
        QCOMPARE(Text::shortPercent(0.07), u"07"_s);
        QCOMPARE(Text::shortPercent(1), u"100"_s);
        QCOMPARE(Text::kilobytes(2101248), u"2,052 K"_s);
        QCOMPARE(Text::clock(479), u"0:07:59"_s);
        QCOMPARE(Text::clock(360000), u"100:00:00"_s);
        QCOMPARE(Text::uptime(3 * 86400 + 7 * 3600 + 46 * 60 + 39), u"3:07:46:39"_s);
    }

    void networkOfProcesses()
    {
        NetworkUsage usage;
        QVERIFY(usage.rates().isEmpty());
        usage.parse("10:00:01");
        usage.parse("10:00:01|PID|42|IN|1000|OUT|200");
        usage.parse("10:00:01|PID|43|IN|5|OUT|0");
        QVERIFY(usage.rates().isEmpty()); // that second is not over
        usage.parse("10:00:02");
        QCOMPARE(usage.rates().value(42), 1200);
        QCOMPARE(usage.rates().value(43), 5);
        usage.parse("nonsense|");
        usage.parse("");
    }

    void processes()
    {
        const FakeFiles proc;
        // A name with everything that makes it hard to read.
        writeProcess(proc, 100, "a) S (b", 1, 0, 100, 5000);
        writeProcess(proc, 200, "a-name-that-is-", 100, 0, 0, 6000);
        proc.write(u"200/cmdline"_s, QByteArray("/usr/bin/a-name-that-is-cut\0--option\0", 37));
        writeProcess(proc, 2, "kthreadd", 0, 0x00200000, 0, 1);
        proc.write(u"not-a-process/stat"_s, "nothing");
        proc.write(u"300/stat"_s, ""); // it ended while reading

        ProcessReader reader(proc.path());
        QHash<qint64, ProcessSample> found = byPid(reader.read(0, 4));
        QCOMPARE(found.size(), 3);
        QCOMPARE(found[100].name, u"a) S (b"_s);
        QCOMPARE(found[100].startTime, 5000);
        QCOMPARE(found[100].uid, getuid());
        QCOMPARE(found[100].cpu, 0);
        QCOMPARE(found[100].memory, 700 * sysconf(_SC_PAGESIZE));
        QCOMPARE(found[100].cgroup, u"/user.slice/some.scope"_s);
        QCOMPARE(found[200].name, u"a-name-that-is-cut"_s);
        QCOMPARE(found[200].command, u"/usr/bin/a-name-that-is-cut --option"_s);
        QCOMPARE(found[200].parent, 100);
        QVERIFY(found[2].kernel);
        QVERIFY(!found[2].disk);
        QVERIFY(!found[200].disk); // of someone else: it cannot be read

        // Two seconds later: a second of one of the four processors, and 3 MB.
        writeProcess(proc, 100, "a) S (b", 1, 0, 100 + sysconf(_SC_CLK_TCK), 5000, 3 << 20);
        found = byPid(reader.read(2, 4));
        QCOMPARE(found[100].cpu, 0.125);
        QCOMPARE(found[100].disk.value(), 1.5 * (1 << 20));

        // Another one with the same pid does not inherit what the first one did.
        writeProcess(proc, 100, "another", 1, 0, 900000, 9000, 50 << 20);
        found = byPid(reader.read(2, 4));
        QCOMPARE(found[100].name, u"another"_s);
        QCOMPARE(found[100].cpu, 0);
        QCOMPARE(found[100].disk.value(), 0);

        proc.remove(u"100"_s);
        QCOMPARE(reader.read(2, 4).size(), 2);
    }

    /** What only the "Details" page shows. */
    void processDetails()
    {
        const FakeFiles proc;
        QByteArrayList fields{"S", "1", "1", "1", "0", "-1", "0", "70", "0", "5", "0"}; // 70 and 5 are the page faults
        const qint64 second = sysconf(_SC_CLK_TCK);
        fields << QByteArray::number(second) << QByteArray::number(second / 2) << "0" << "0" << "15" << "-5" << "12" << "0" << "5000" << "0" << "0";
        while (fields.size() < 38) {
            fields << "0";
        }
        fields << "2"; // SCHED_RR
        proc.write(u"100/stat"_s, "100 (some) " + fields.join(' ') + '\n');
        proc.write(u"100/statm"_s, "5000 1000 300 1 0 40 0\n");
        proc.write(u"100/sessionid"_s, "3\n");
        proc.write(u"100/io"_s, "rchar: 4096\nwchar: 512\nsyscr: 7\nsyscw: 8\nread_bytes: 0\nwrite_bytes: 0\n");
        proc.write(u"100/exe"_s,
                   QByteArray("\x7f"
                              "ELF")
                       + QByteArray(14, '\0') + QByteArray("\xb7\0", 2));
        proc.write(u"200/stat"_s, "200 (daemon) " + fields.first(36).join(' ') + '\n');
        proc.write(u"200/sessionid"_s, "4294967295");
        ProcessReader reader(proc.path());
        QHash<qint64, ProcessSample> found = byPid(reader.read(0, 4));
        const ProcessSample &some = found[100];
        QCOMPARE(some.cpuTime, 1500);
        QCOMPARE(some.niceness, -5);
        QVERIFY(some.realTime);
        QCOMPARE(some.threads, 12);
        QCOMPARE(some.pageFaults, 75);
        QCOMPARE(some.newPageFaults, 0);
        QCOMPARE(some.sharedMemory, 300 * sysconf(_SC_PAGESIZE));
        QCOMPARE(some.committed, 40 * sysconf(_SC_PAGESIZE));
        QCOMPARE(some.session, 3);
        QCOMPARE(some.architecture, ProcessSample::Arm64);
        QCOMPARE(some.reads, 7);
        QCOMPARE(some.writes, 8);
        QCOMPARE(some.readBytes, 4096);
        QCOMPARE(some.writtenBytes, 512);
        QCOMPARE(found[200].session, -1);
        QCOMPARE(found[200].architecture, ProcessSample::Unknown);
        QVERIFY(!found[200].realTime);

        fields[7] = "90";
        proc.write(u"100/stat"_s, "100 (some) " + fields.join(' ') + '\n');
        QCOMPARE(byPid(reader.read(1, 4))[100].newPageFaults, 20);
    }

    /** What is not looked at each time, and what makes it be looked at before. */
    void processesThatChange()
    {
        const FakeFiles proc;
        const auto write = [&proc](qint64 resident, qint64 faults) {
            proc.write(u"100/stat"_s,
                       "100 (some) T 1 1 1 0 -1 0 " + QByteArray::number(faults) + " 0 0 0 0 0 0 0 20 0 3 0 5000 9000 " + QByteArray::number(resident) + "\n");
            proc.write(u"100/statm"_s, "9 " + QByteArray::number(resident) + " 0 1 0 1 0\n");
        };
        write(10, 0);
        proc.write(u"100/cgroup"_s, "0::/user.slice/some.scope\n");
        ProcessReader reader(proc.path());
        ProcessSample sample;
        for (int i = 0; i < 4; ++i) {
            sample = reader.read(1, 1).value(0);
        }
        QVERIFY(sample.stopped);
        QCOMPARE(sample.memory, 10 * sysconf(_SC_PAGESIZE));
        QCOMPARE(sample.cgroup, u"/user.slice/some.scope"_s);
        QCOMPARE(sample.handles, 0);
        QVERIFY(!sample.disk);

        // Its memory, at once.
        write(20, 0);
        QCOMPARE(reader.read(1, 1).value(0).memory, 20 * sysconf(_SC_PAGESIZE));
        write(20, 7);
        proc.write(u"100/statm"_s, "9 20 5 1 0 1 0\n");
        QCOMPARE(reader.read(1, 1).value(0).memory, 15 * sysconf(_SC_PAGESIZE));
        // The rest, before long.
        proc.write(u"100/cgroup"_s, "0::/user.slice/other.scope\n");
        proc.write(u"100/io"_s, "read_bytes: 5\n");
        QCOMPARE(reader.controlGroup(100), u"/user.slice/other.scope"_s);
        for (int i = 0; i < 8; ++i) {
            sample = reader.read(1, 1).value(0);
        }
        QCOMPARE(sample.cgroup, u"/user.slice/other.scope"_s);
        QCOMPARE(sample.disk.value(), 0);
        // And its name, whenever it wants.
        proc.write(u"100/stat"_s, "100 (renamed) S 1 1 1 0 -1 0 0 0 0 0 0 0 0 0 20 0 3 0 5000 9000 20\n");
        QCOMPARE(reader.read(1, 1).value(0).name, u"renamed"_s);
        QCOMPARE(reader.controlGroup(12345), QString());
    }

    /** With the real /proc, whose files stop working when their process ends. */
    void openFiles()
    {
        const auto kept = [](const QString &folder = u"/proc/"_s) {
            int count = 0;
            for (QDirIterator it(u"/proc/self/fd"_s, QDir::System | QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot); it.hasNext();) {
                it.next();
                count += it.fileName().toInt() >= 1024 && it.fileInfo().symLinkTarget().startsWith(folder) ? 1 : 0;
            }
            return count;
        };
        rlimit before = {};
        QCOMPARE(getrlimit(RLIMIT_NOFILE, &before), 0);
        if (before.rlim_max < 2048) {
            QSKIP("There cannot be so many files open here");
        }
        QCOMPARE(kept(), 0);
        QProcess child;
        child.start(u"sleep"_s, {u"60"_s});
        QVERIFY(child.waitForStarted());
        ProcessReader reader;
        const auto find = [&reader, &child] {
            return byPid(reader.read(1, 1)).value(child.processId());
        };
        QTRY_COMPARE(find().name, u"sleep"_s);
        QVERIFY(find().handles >= 3);
        QVERIFY(find().memory > 0);
        QVERIFY(find().disk);
        const QString folder = u"/proc/%1/"_s.arg(child.processId());
        QCOMPARE(kept(folder), 3);

        // Nobody else notices: neither this program nor the ones that it starts.
        rlimit after = {};
        QCOMPARE(getrlimit(RLIMIT_NOFILE, &after), 0);
        QCOMPARE(after.rlim_cur, before.rlim_cur);
        const int other = ::open("/dev/null", O_RDONLY | O_CLOEXEC);
        QVERIFY(other >= 0 && other < 1024);
        ::close(other);
        QProcess heir;
        heir.start(u"sh"_s, {u"-c"_s, u"ls /proc/self/fd | sort -n | tail -1; ulimit -n"_s});
        QVERIFY(heir.waitForFinished());
        const QList<QByteArray> lines = heir.readAllStandardOutput().split('\n');
        QVERIFY(lines.value(0).toInt() < 10);
        QCOMPARE(lines.value(1).toULongLong(), before.rlim_cur);

        reader.closeFiles();
        QCOMPARE(kept(), 0);
        QCOMPARE(find().name, u"sleep"_s);
        QCOMPARE(kept(folder), 3);
        child.kill();
        QVERIFY(child.waitForFinished());
        QCOMPARE(find().pid, 0);
        QCOMPARE(kept(folder), 0);
        QVERIFY(kept() > 0);

        // Another thing in the same place is found, although the previous one was still open.
        const FakeFiles files;
        KeptFile file;
        char buffer[16];
        const QByteArray path = QFile::encodeName(files.path(u"some"_s));
        QVERIFY(file.read(path.constData(), buffer).isEmpty());
        files.write(u"some"_s, "one");
        QCOMPARE(file.read(path.constData(), buffer), "one");
        files.write(u"some"_s, "two, and longer than what there is room for");
        QCOMPARE(file.read(path.constData(), buffer), "two, and longer ");
        KeptFile whole;
        QVERIFY(whole.sizeOfFolder(QFile::encodeName(files.path()).constData()));
        QVERIFY(!KeptFile().sizeOfFolder(path.constData())); // it is not one
    }

    void units()
    {
        const FakeFiles sys;
        const FakeFiles proc;
        sys.write(u"block/fake/device/model"_s, "fake");
        sys.write(u"block/fake/size"_s, "2048\n");
        sys.write(u"block/fake/dev"_s, "8:0\n");
        const QString manager = u"/user.slice/user-1.slice/user@1.service/app.slice/"_s;
        const QString first = manager + u"app-some-1.scope"_s;
        const QString second = manager + u"app-some-2.scope"_s;
        const QString known = manager + u"app-known-1.scope"_s;
        const QString service = u"/system.slice/a.service"_s;
        const auto spend = [&](const QByteArray &bytes) {
            for (const QString &unit : {first, second, known, service}) {
                sys.write(u"fs/cgroup"_s + unit + u"/io.stat"_s, "8:0 rbytes=" + bytes + " wbytes=0 rios=1\n9:9 rbytes=77 wbytes=77\n");
            }
        };
        spend("1000");
        sys.write(u"fs/cgroup"_s + service + u"/cpu.weight"_s, "1\n");
        sys.write(u"fs/cgroup"_s + service + u"/cpu.idle"_s, "1\n");
        sys.write(u"fs/cgroup"_s + first + u"/cpu.weight"_s, "300\n");
        sys.write(u"fs/cgroup"_s + first + u"/cpu.idle"_s, "0\n");
        sys.write(u"fs/cgroup"_s + second + u"/cgroup.freeze"_s, "1\n");

        SystemReader reader(proc.path(), sys.path());
        const auto read = [&] {
            Snapshot snapshot;
            reader.read(snapshot, 1);
            const auto add = [&snapshot](const QString &group, bool disk) {
                ProcessSample process;
                process.cgroup = group;
                process.disk = disk ? std::optional<double>(1) : std::nullopt;
                snapshot.processes.append(process);
            };
            add(first, true);
            add(first + u"/inside"_s, false);
            add(second, true);
            add(known, true);
            add(service, false);
            add(QString(), false); // a thread of the kernel
            reader.readUnits(snapshot, 2);
            return snapshot.units;
        };
        QHash<QString, UnitSample> units = read();
        QCOMPARE(units.size(), 4);
        QCOMPARE(units[first].disk.value(), 0);
        spend("5000");
        units = read();
        QCOMPARE(units[first].disk.value(), 2000);
        QCOMPARE(units[second].disk.value(), 2000); // of the same application, which is shown as a whole
        QCOMPARE(units[service].disk.value(), 2000);
        QVERIFY(!units[known].disk); // that of its processes is known
        QCOMPARE(units[service].weight, 0);
        QCOMPARE(units[first].weight, 300);
        QVERIFY(!units[known].weight);
        QVERIFY(units[second].frozen);
        QVERIFY(!units[first].frozen);

        sys.write(u"fs/cgroup"_s + service + u"/cpu.idle"_s, "0\n");
        QCOMPARE(read()[service].weight, 1);
        reader.closeFiles();
        QVERIFY(read()[second].frozen);
    }

    /** With a made-up rpm, that does not know everything and has a file in two packages. */
    void packages()
    {
        const FakeFiles files;
        files.write(u"rpm"_s,
                    "#!/bin/sh\nfor file; do case $file in\n"
                    "*/a) printf 'Acme\\tThe first\\n';;\n"
                    "*/b) printf 'Acme\\tTwice\\nOther\\tTwice, too\\n';;\n"
                    "*/c) printf '(none)\\tMade at home\\n';;\n"
                    "*/d) echo \"file $file is not owned by any package\";;\n"
                    "esac; done\n");
        QFile::setPermissions(files.path(u"rpm"_s), QFile::ReadOwner | QFile::ExeOwner);
        for (const QString &name : {u"a"_s, u"b"_s, u"c"_s, u"d"_s}) {
            files.write(name, "x");
        }
        Packages packages(files.path(u"rpm"_s));
        QSignalSpy changed(&packages, &Packages::changed);
        for (const QString &name : {u"a"_s, u"b"_s, u"c"_s, u"d"_s, u"missing"_s}) {
            QVERIFY(packages.of(files.path(name)).summary.isEmpty());
        }
        QTRY_COMPARE(changed.size(), 1);
        QCOMPARE(packages.of(files.path(u"a"_s)).vendor, u"Acme"_s);
        QCOMPARE(packages.of(files.path(u"a"_s)).summary, u"The first"_s);
        QCOMPARE(packages.of(files.path(u"b"_s)).summary, u"Twice"_s);
        QCOMPARE(packages.of(files.path(u"c"_s)).vendor, QString());
        QCOMPARE(packages.of(files.path(u"c"_s)).summary, u"Made at home"_s);
        QCOMPARE(packages.of(files.path(u"d"_s)).summary, QString());
        QCOMPARE(packages.of(files.path(u"missing"_s)).summary, QString());

        Packages none(files.path(u"no-rpm-here"_s));
        QVERIFY(none.of(files.path(u"a"_s)).summary.isEmpty());
    }

    void startup()
    {
        const FakeFiles user;
        const FakeFiles system;
        const auto entry = [](const QByteArray &name, const QByteArray &more = {}) {
            return "[Desktop Entry]\nType=Application\nName=" + name + "\nExec=true --quiet\n" + more;
        };
        system.write(u"autostart/both.desktop"_s, entry("Of the system", "Icon=both\n"));
        system.write(u"autostart/only-dash.desktop"_s, entry("Not measured"));
        system.write(u"autostart/gnome.desktop"_s, entry("Only for GNOME", "OnlyShowIn=GNOME;\n"));
        system.write(u"autostart/not-here.desktop"_s, entry("Not for KDE", "NotShowIn=KDE;\n"));
        system.write(u"autostart/part.desktop"_s, entry("Part of the desktop", "X-systemd-skip=true\n"));
        system.write(u"autostart/early.desktop"_s, entry("Early", "X-GNOME-Autostart-Phase=Initialization\n"));
        system.write(u"autostart/gone.desktop"_s, entry("Uninstalled", "TryExec=no-such-program\n"));
        user.write(u"autostart/both.desktop"_s, entry("Of the user", "Hidden=true\n"));
        user.write(u"autostart/mine.desktop"_s, entry("Mine"));
        user.write(u"measures"_s, "Id=app-only\\x2ddash@autostart.service\nCPUUsageNSec=1500000000\n\nId=app-mine@autostart.service\nCPUUsageNSec=[not set]\n");
        qputenv("XDG_CURRENT_DESKTOP", "KDE");
        const Startup startup(user.path(), {system.path()}, user.path(u"aegis"_s), user.path(u"measures"_s));
        const auto find = [&startup](const QString &id) {
            for (const StartupEntry &entry : startup.read()) {
                if (entry.id == id) {
                    return entry;
                }
            }
            return StartupEntry();
        };
        QCOMPARE(startup.read().size(), 3);
        QCOMPARE(find(u"both"_s).name, u"Of the user"_s);
        QVERIFY(find(u"both"_s).ofSystem);
        QVERIFY(!find(u"both"_s).enabled);
        QVERIFY(find(u"mine"_s).enabled);
        QVERIFY(!find(u"mine"_s).ofSystem);
        QVERIFY(!find(u"mine"_s).cost);
        QCOMPARE(find(u"only-dash"_s).cost->cpu, 1500);
        QVERIFY(!find(u"only-dash"_s).cost->time);

        // One of the system is turned off with a file of the user's, and turned on without it.
        const QString own = user.path(u"autostart/only-dash.desktop"_s);
        QCOMPARE(startup.setEnabled(u"only-dash"_s, false), QString());
        QVERIFY(QFile::exists(own));
        QVERIFY(!find(u"only-dash"_s).enabled);
        QCOMPARE(find(u"only-dash"_s).name, u"Not measured"_s);
        QCOMPARE(startup.setEnabled(u"only-dash"_s, true), QString());
        QVERIFY(!QFile::exists(own));
        QVERIFY(find(u"only-dash"_s).enabled);

        // The one that the user had changed is not lost.
        QCOMPARE(startup.setEnabled(u"both"_s, true), QString());
        QVERIFY(find(u"both"_s).enabled);
        QCOMPARE(find(u"both"_s).name, u"Of the user"_s);
        QCOMPARE(startup.setEnabled(u"mine"_s, false), QString());
        QVERIFY(!find(u"mine"_s).enabled);
        QCOMPARE(startup.setEnabled(u"mine"_s, true), QString());
        QVERIFY(find(u"mine"_s).enabled);

        // A link to the one of the menu: that one is left as it is.
        user.write(u"menu/linked.desktop"_s, entry("Linked"));
        const QByteArray before = Files::read(user.path(u"menu/linked.desktop"_s));
        QVERIFY(QFile::link(user.path(u"menu/linked.desktop"_s), user.path(u"autostart/linked.desktop"_s)));
        QCOMPARE(startup.setEnabled(u"linked"_s, false), QString());
        QVERIFY(!find(u"linked"_s).enabled);
        QCOMPARE(Files::read(user.path(u"menu/linked.desktop"_s)), before);

        QVERIFY(!startup.setEnabled(u"no-such-thing"_s, false).isEmpty());
        QVERIFY(!QFile::exists(user.path(u"autostart/no-such-thing.desktop"_s)));

        // One of the menu is added as it is, and again it is only enabled.
        QString id;
        const Program linked{user.path(u"menu/linked.desktop"_s), u"Linked"_s, u"true"_s, {}};
        QVERIFY(QFile::remove(user.path(u"autostart/linked.desktop"_s)));
        QCOMPARE(startup.add(linked, &id), QString());
        QCOMPARE(id, u"linked"_s);
        QCOMPARE(Files::read(user.path(u"autostart/linked.desktop"_s)), before);
        QCOMPARE(startup.setEnabled(id, false), QString());
        QCOMPARE(startup.add(linked, &id), QString());
        QVERIFY(find(u"linked"_s).enabled);
        QCOMPARE(startup.add({user.path(u"menu/no-such-thing.desktop"_s), u"Gone"_s, {}, {}}, &id), u"“Gone” could not be added to the startup."_s);
        // It is there, but it does not open here.
        QVERIFY(!startup.add({user.path(u"menu/gnome.desktop"_s), u"Only for GNOME"_s, {}, {}}, &id).isEmpty());
        // One that this desktop would not open does not stay there doing nothing.
        user.write(u"menu/other.desktop"_s, entry("Other", "OnlyShowIn=GNOME;\n"));
        QVERIFY(!startup.add({user.path(u"menu/other.desktop"_s), u"Other"_s, {}, {}}, &id).isEmpty());
        QVERIFY(!QFile::exists(user.path(u"autostart/other.desktop"_s)));
        // A command, each time in its own file.
        const Program command{{}, u"a/b"_s, u"true --with \"two words\""_s, u"icon"_s};
        QCOMPARE(startup.add(command, &id), QString());
        QCOMPARE(id, u"a-b"_s);
        QCOMPARE(find(id).name, u"a/b"_s);
        QCOMPARE(find(id).command, command.command);
        QCOMPARE(find(id).icon, u"icon"_s);
        QCOMPARE(startup.add(command, &id), QString());
        QCOMPARE(id, u"a-b-2"_s);

        // Only those of the user can go.
        // The wastebasket needs it, and a container may not have it.
        QVERIFY(QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)));
        QCOMPARE(startup.remove(id), QString());
        QVERIFY(!QFile::exists(user.path(u"autostart/a-b-2.desktop"_s)));
        QVERIFY(QFile::exists(user.path(u"autostart/a-b.desktop"_s)));
        QVERIFY(!startup.remove(u"both"_s).isEmpty());
        QVERIFY(QFile::exists(user.path(u"autostart/both.desktop"_s)));
        QVERIFY(!startup.remove(u"no-such-thing"_s).isEmpty());
    }

    /** What the monitor of Aegis writes, in crates/aegis-core/src/startup.rs. */
    void startupCosts()
    {
        const FakeFiles user;
        const auto write = [&user](const QString &id) {
            user.write(u"autostart/"_s + id + ".desktop"_L1, "[Desktop Entry]\nType=Application\nName=" + id.toUtf8() + "\nExec=true\n");
        };
        write(u"both"_s);
        write(u"only-ours"_s);
        write(u"still-busy"_s);
        user.write(u"measures"_s, "Id=app-both@autostart.service\nCPUUsageNSec=900000000\n\nId=app-only\\x2dours@autostart.service\nCPUUsageNSec=7000000\n");
        const auto aegis = [&user](qint64 measured) {
            user.write(u"aegis"_s,
                       "{\"version\": 1, \"apps\": {\"both\": {\"measured\": " + QByteArray::number(measured)
                           + ", \"cpu_ms\": 1498, \"disk_bytes\": 5000000000, \"ready_ms\": 1509}, \"still-busy\": {\"measured\": 5, \"cpu_ms\": 59413, "
                             "\"disk_bytes\": null, \"ready_ms\": 60000}}}");
        };
        qputenv("XDG_CURRENT_DESKTOP", "KDE");
        const Startup startup(user.path(), {}, user.path(u"aegis"_s), user.path(u"measures"_s));
        const auto cost = [&startup](const QString &id) {
            for (const StartupEntry &entry : startup.read()) {
                if (entry.id == id) {
                    return entry.cost.value_or(StartupCost{.cpu = -1});
                }
            }
            return StartupCost{.cpu = -2};
        };
        QCOMPARE(cost(u"both"_s).cpu, 900);
        QCOMPARE(cost(u"still-busy"_s).cpu, -1);

        aegis(QDateTime::currentSecsSinceEpoch() - 5);
        QCOMPARE(cost(u"both"_s).cpu, 1498);
        QCOMPARE(cost(u"both"_s).disk.value(), 5'000'000'000);
        QCOMPARE(cost(u"both"_s).time.value(), 1509);
        QVERIFY(cost(u"both"_s).finished);
        QCOMPARE(cost(u"only-ours"_s).cpu, 7);
        QVERIFY(!cost(u"still-busy"_s).disk);
        QVERIFY(!cost(u"still-busy"_s).finished);

        // Aegis was removed days ago, and ours goes on.
        aegis(QDateTime::currentSecsSinceEpoch() - 5 * 86400);
        QCOMPARE(cost(u"both"_s).cpu, 900);
        user.write(u"aegis"_s, "{");
        QCOMPARE(cost(u"both"_s).cpu, 900);
    }

    void serviceFiles()
    {
        QCOMPARE(Services::state(u"active"_s, u"running"_s), Service::Running);
        QCOMPARE(Services::state(u"active"_s, u"exited"_s), Service::Finished);
        QCOMPARE(Services::state(u"inactive"_s, u"dead"_s), Service::Stopped);
        QCOMPARE(Services::state(u"failed"_s, u"failed"_s), Service::Failed);
        QCOMPARE(Services::state(u"activating"_s, u"auto-restart"_s), Service::Starting);
        QCOMPARE(Services::state(u"deactivating"_s, u"stop-sigterm"_s), Service::Stopping);
        const FakeFiles files;
        files.write(u"some.service"_s, "[Unit]\nDescription=Does something\n[Service]\nSlice=background.slice\n");
        Service service;
        service.file = files.path(u"some.service"_s);
        Services::readFile(service);
        QCOMPARE(service.description, u"Does something"_s);
        QCOMPARE(service.slice, u"background.slice"_s);
    }

    void computer()
    {
        const FakeFiles proc;
        const FakeFiles sys;
        proc.write(u"cpuinfo"_s,
                   "processor : 0\nmodel name : Some CPU\nphysical id : 0\ncore id : 0\nflags : fpu svm\n\n"
                   "processor : 1\nmodel name : Some CPU\nphysical id : 0\ncore id : 0\nflags : fpu svm\n");
        proc.write(u"stat"_s, "cpu 0 0 0 0 0 0 0 0 0 0\ncpu0 0 0 0 0 0 0 0 0 0 0\ncpu1 0 0 0 0 0 0 0 0 0 0\nintr 5\n");
        proc.write(u"uptime"_s, "3661.55 100.0\n");
        proc.write(u"meminfo"_s, "MemTotal: 1000 kB\nMemFree: 200 kB\nMemAvailable: 600 kB\nDirty: 8 kB\nWriteback: 2 kB\nCommitted_AS: 3000 kB\n");
        proc.write(u"swaps"_s, "Filename Type Size Used Priority\n/dev/fake2 partition 100 0 -2\n");
        proc.write(u"self/mountinfo"_s,
                   "1 0 0:1 / / ro - overlay composefs ro\n"
                   "2 1 0:2 /root /sysroot ro - btrfs /dev/fake1 rw\n"
                   "3 1 0:2 /home /var/home rw - btrfs /dev/fake1 rw\n"
                   "4 1 0:3 / /mnt/My\\040files rw - ext4 /dev/other1 rw\n"
                   "broken line\n");
        for (const QString &disk : {u"fake"_s, u"other"_s}) {
            sys.write(u"block/"_s + disk + u"/device/model"_s, disk.toUtf8() + " model  \n");
            sys.write(u"block/"_s + disk + u"/size"_s, "2048\n");
            sys.write(u"block/"_s + disk + u"/removable"_s, "0\n");
            sys.write(u"block/"_s + disk + u"/queue/rotational"_s, disk == "fake"_L1 ? "0\n" : "1\n");
            sys.write(u"block/"_s + disk + u"/stat"_s, "0 0 0 0 0 0 0 0 0 0 0\n");
            sys.write(u"block/%1/%1"_s.arg(disk) + u"1/size"_s, "1024\n");
        }
        sys.write(u"block/fake/fake2/size"_s, "512\n");
        sys.write(u"block/loop0/size"_s, "2048\n");
        sys.write(u"class/net/lan0/device/vendor"_s, "0\n");
        sys.write(u"class/net/lan0/operstate"_s, "up\n");
        sys.write(u"class/net/lan0/speed"_s, "1000\n");
        sys.write(u"class/net/lan0/statistics/rx_bytes"_s, "1000\n");
        sys.write(u"class/net/lan0/statistics/tx_bytes"_s, "1000\n");
        sys.write(u"class/net/lan1/device/vendor"_s, "0\n");
        sys.write(u"class/net/lan1/operstate"_s, "down\n");
        sys.write(u"class/net/veth0/operstate"_s, "up\n");

        SystemReader reader(proc.path(), sys.path());
        QCOMPARE(reader.cores(), 2);
        Snapshot first;
        reader.read(first, 0);
        QCOMPARE(first.cpu.load.total, 0);
        QCOMPARE(first.cpu.model, u"Some CPU"_s);
        QCOMPARE(first.cpu.physicalCores, 1);
        QCOMPARE(first.cpu.sockets, 1);
        QVERIFY(first.cpu.virtualization);
        QCOMPARE(first.cpu.uptime, 3661);

        // user 30, system 20, idle 40, waiting for the disk 10
        proc.write(u"stat"_s, "cpu 30 0 20 40 10 0 0 0 0 0\ncpu0 100 0 0 0 0 0 0 0 0 0\ncpu1 0 0 0 100 0 0 0 0 0 0\nintr 5\n");
        // Half a second busy in two: 100 sectors read in 10 operations that waited 50 ms.
        sys.write(u"block/fake/stat"_s, "10 0 100 50 0 0 0 0 0 500 0\n");
        sys.write(u"class/net/lan0/statistics/rx_bytes"_s, "5000\n");
        Snapshot second;
        reader.read(second, 2);
        QCOMPARE(second.cpu.load.total, 0.5);
        QCOMPARE(second.cpu.load.kernel, 0.2);
        QCOMPARE(second.cpu.cores.size(), 2);
        QCOMPARE(second.cpu.cores[0].total, 1);
        QCOMPARE(second.cpu.cores[1].total, 0);
        QCOMPARE(second.memory.used(), 400 * 1024);
        QCOMPARE(second.memory.modified, 10 * 1024);
        QCOMPARE(second.memory.committed, 3000 * 1024);

        QCOMPARE(second.disks.size(), 2);
        const DiskSample &disk = second.disks[0];
        QCOMPARE(disk.device, u"fake"_s);
        QCOMPARE(disk.model, u"fake model"_s);
        QCOMPARE(disk.kind, DiskSample::Ssd);
        QCOMPARE(disk.capacity, 1 << 20);
        QCOMPARE(disk.formatted, 1536 * 512);
        QCOMPARE(disk.places, QStringList{u"/"_s});
        QVERIFY(disk.system);
        QVERIFY(disk.swap);
        QCOMPARE(disk.active, 0.25);
        QCOMPARE(disk.read, 25600);
        QCOMPARE(disk.response, 5);
        QCOMPARE(second.disks[1].kind, DiskSample::Hdd);
        QCOMPARE(second.disks[1].places, QStringList{u"My files"_s});
        QVERIFY(!second.disks[1].system);

        QCOMPARE(second.networks.size(), 1);
        QCOMPARE(second.networks[0].device, u"lan0"_s);
        QCOMPARE(second.networks[0].received, 2000);
        QCOMPARE(second.networks[0].sent, 0);
        QCOMPARE(second.networks[0].speed, 1e9);

        // With nobody looking: what goes in the graphs, and the rest as it was.
        proc.write(u"stat"_s, "cpu 60 0 40 80 20 0 0 0 0 0\ncpu0 200 0 0 0 0 0 0 0 0 0\ncpu1 0 0 0 200 0 0 0 0 0 0\nintr 5\n");
        proc.write(u"uptime"_s, "4000.55 100.0\n");
        sys.write(u"class/net/lan0/statistics/rx_bytes"_s, "7000\n");
        Snapshot third;
        third.brief = true;
        reader.read(third, 2);
        QCOMPARE(third.cpu.load.total, 0.5);
        QCOMPARE(third.networks[0].received, 1000);
        QCOMPARE(third.disks.size(), 2);
        QCOMPARE(third.cpu.uptime, 3661);
        // A disk that appears meanwhile is there as soon as somebody looks.
        for (const QString &file : {u"device/model"_s, u"size"_s, u"stat"_s}) {
            sys.write(u"block/new/"_s + file, "2048 0 0 0 0 0 0 0 0 0 0\n");
        }
        sys.write(u"block/new/size"_s, "2048\n");
        Snapshot fourth;
        reader.read(fourth, 2);
        QCOMPARE(fourth.disks.size(), 3);
        QCOMPARE(fourth.cpu.uptime, 4000);
    }

    /** Nothing there: a container, or a system that is not what we expect. */
    void emptyComputer()
    {
        const FakeFiles nothing;
        SystemReader reader(nothing.path(), nothing.path());
        Snapshot snapshot;
        reader.read(snapshot, 0);
        reader.read(snapshot, 1);
        QCOMPARE(reader.cores(), 1);
        QVERIFY(snapshot.disks.isEmpty());
        QVERIFY(ProcessReader(nothing.path()).read(1, 1).isEmpty());
        QVERIFY(ProcessReader(nothing.path(u"missing"_s)).read(1, 1).isEmpty());
    }

private:
    static void
    writeProcess(const FakeFiles &proc, qint64 pid, const QByteArray &name, qint64 parent, quint64 flags, quint64 ticks, quint64 startTime, qint64 written = -1)
    {
        const QString folder = QString::number(pid) + u'/';
        proc.write(folder + u"stat"_s,
                   QByteArray::number(pid) + " (" + name + ") S " + QByteArray::number(parent) + " 1 1 0 -1 " + QByteArray::number(flags) + " 0 0 0 0 "
                       + QByteArray::number(ticks) + " 0 0 0 20 0 3 0 " + QByteArray::number(startTime) + " 0 0\n");
        proc.write(folder + u"statm"_s, "5000 1000 300 1 0 1 0\n");
        proc.write(folder + u"cgroup"_s, "0::/user.slice/some.scope\n");
        if (written >= 0) {
            proc.write(folder + u"io"_s, "rchar: 99\nread_bytes: 0\nwrite_bytes: " + QByteArray::number(written) + "\ncancelled_write_bytes: 7\n");
        } else if (pid == 100) {
            proc.write(folder + u"io"_s, "rchar: 99\nread_bytes: 0\nwrite_bytes: 0\n");
        }
    }
    static QHash<qint64, ProcessSample> byPid(const QList<ProcessSample> &processes)
    {
        QHash<qint64, ProcessSample> result;
        for (const ProcessSample &process : processes) {
            result.insert(process.pid, process);
        }
        return result;
    }
};

QTEST_GUILESS_MAIN(ReadersTest)
#include "readerstest.moc"
