#include "application.h"
#include "tray.h"

#include <KLocalizedString>
#include <QApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QDBusVirtualObject>
#include <QDialog>
#include <QFile>
#include <QIcon>
#include <QLineEdit>
#include <QProcess>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTest>

#include <limits>
#include <sched.h>
#include <sys/resource.h>

using namespace Qt::StringLiterals;

namespace
{
QStringList s_complaints;

void listen(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    // What our files say, and not what is missing in the place where the test runs.
    if (type != QtDebugMsg && type != QtInfoMsg
        && (message.contains("qrc:/qt/qml/org/taskmanager"_L1) || QByteArrayView(context.file).contains("org/taskmanager"))) {
        s_complaints << message;
    }
    fprintf(stderr, "%s\n", qPrintable(message));
}
}

namespace
{
/** Takes the place of the user's systemd, where there is none, and writes down what is asked of it. */
class FakeManager : public QDBusVirtualObject
{
public:
    QStringList calls;
    QString introspect(const QString &) const override
    {
        return {};
    }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override
    {
        if (message.member() != "SetUnitProperties"_L1) {
            return false;
        }
        QString call = message.arguments()[0].toString();
        const auto properties = message.arguments()[2].value<QDBusArgument>();
        properties.beginArray();
        while (!properties.atEnd()) {
            QString name;
            QDBusVariant value;
            properties.beginStructure();
            properties >> name >> value;
            properties.endStructure();
            const qulonglong number = value.variant().toULongLong();
            call += u' ' + name + u'=' + (number == std::numeric_limits<qulonglong>::max() ? u"unset"_s : QString::number(number));
        }
        properties.endArray();
        calls << call;
        return connection.send(message.createReply());
    }
};
}

/** The whole application, with the processes of where it runs. It only ends its own. */
class WindowTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        // In scripts/sandbox.sh everything is thrown away, and there it is wanted with its theme.
        QStandardPaths::setTestModeEnabled(qEnvironmentVariableIsEmpty("TASKMANAGER_SANDBOX"));
        QFile::remove(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/taskmanagerrc"_L1);
        KLocalizedString::setApplicationDomain("taskmanager");
        KLocalizedString::setLanguages({u"en"_s});
        qInstallMessageHandler(listen);
        QGuiApplication::styleHints()->setMouseDoubleClickInterval(50); // to click many times without waiting
        if (const QString style = QQuickStyle::name(); style.isEmpty() || style == "Fusion"_L1) {
            QQuickStyle::setStyle(u"org.kde.desktop"_s); // as in main()
        }
        m_application = std::make_unique<Application>();
        QVERIFY(m_application->load());
        m_application->show();
        m_window = m_application->window();
        QVERIFY(QTest::qWaitForWindowExposed(m_window));
    }
    void cleanup()
    {
        QCOMPARE(s_complaints, QStringList());
    }
    void cleanupTestCase()
    {
        m_application.reset();
        qInstallMessageHandler(nullptr);
    }

    void lists()
    {
        QTRY_VERIFY(find(u"windowtest"_s) || find(u"System kernel"_s) || !texts(u"MB"_s).isEmpty());
        QVERIFY(find(u"Name"_s));
        QVERIFY(find(u"CPU"_s));
        QVERIFY(!find(u"PID"_s)); // hidden to begin with
    }

    void searchesAndEnds()
    {
        QProcess process;
        process.start(u"sleep"_s, {u"98.7"_s});
        QVERIFY(process.waitForStarted());
        // By its pid, there can only be one.
        QTest::keyClick(m_window, Qt::Key_F, Qt::ControlModifier);
        const QString pid = QString::number(process.processId());
        for (const QChar digit : pid) {
            QTest::keyClick(m_window, digit.toLatin1());
        }
        QTRY_VERIFY(m_application->processes().rowCount() == 2); // with the title of its section
        QVERIFY(!button(u"End task"_s)->isEnabled());
        clickRow(1);
        QTRY_VERIFY(button(u"End task"_s)->isEnabled());
        if (selectedPids() != QVariantList{process.processId()}) {
            // It shares its control group with whoever started the test.
            QTest::keyClick(m_window, Qt::Key_Right);
            // There may be so many that it is not in sight.
            for (int i = 0; i < 100 && selectedPids() != QVariantList{process.processId()}; ++i) {
                QTest::keyClick(m_window, Qt::Key_Down);
            }
        }
        // Before anything else: nobody but ours is going to end.
        QCOMPARE(selectedPids(), QVariantList{process.processId()});
        click(button(u"End task"_s));
        // It asks first if it looks like a part of the system.
        QTRY_VERIFY(process.state() == QProcess::NotRunning || find(u"End process"_s));
        if (QQuickItem *confirm = find(u"End process"_s)) {
            QCOMPARE(process.state(), QProcess::Running);
            shoot(u"confirm"_s);
            click(confirm);
        }
        QTRY_COMPARE(process.state(), QProcess::NotRunning);
        QTRY_VERIFY(find(u"Nothing matches “%1”"_s.arg(pid)));
        QTRY_VERIFY(!button(u"End task"_s)->isEnabled());
        click(button(u"Clear the search"_s));
        QTRY_VERIFY(texts(u"MB/s"_s).size() > 0);
    }

    /** After choosing a row, the keys are for the table and no longer for the search box. */
    void keyboard()
    {
        QTest::keyClick(m_window, Qt::Key_F, Qt::ControlModifier);
        clickRow(1);
        const QString first = m_application->processes().selectedKey();
        QVERIFY(!first.isEmpty());
        QTest::keyClick(m_window, Qt::Key_Down);
        QVERIFY(m_application->processes().selectedKey() != first);
        QTest::keyClick(m_window, Qt::Key_Up);
        QCOMPARE(m_application->processes().selectedKey(), first);
    }

    void sorts()
    {
        click(find(u"Memory"_s));
        QTRY_COMPARE(m_application->processes().sortColumn(), ProcessModel::Memory);
        QVERIFY(m_application->processes().sortDescending());
        click(find(u"Memory"_s));
        QTRY_VERIFY(!m_application->processes().sortDescending());
        click(find(u"Name"_s));
        QTRY_COMPARE(m_application->processes().sortColumn(), ProcessModel::Name);
    }

    void menus()
    {
        click(button(u"See more"_s));
        QTRY_VERIFY(find(u"Group by type"_s));
        shoot(u"menu"_s);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(!find(u"Group by type"_s));

        clickRow(1, Qt::RightButton);
        QTRY_VERIFY(find(u"Search online"_s));
        shoot(u"row"_s);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(!find(u"Search online"_s));

        // The columns, with the other button on the header.
        click(find(u"Status"_s), Qt::RightButton);
        QTRY_VERIFY(find(u"GPU engine"_s));
        shoot(u"columns"_s);
        click(find(u"PID"_s));
        QTRY_VERIFY(!find(u"GPU engine"_s));
        QTRY_VERIFY(find(u"PID"_s));

        click(button(u"Run new task"_s));
        QTRY_VERIFY(find(u"Browse…"_s));
        shoot(u"run"_s);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(!find(u"Browse…"_s));
    }

    void performance()
    {
        click(button(u"Performance"_s));
        QTRY_VERIFY(find(u"Up time"_s));
        QVERIFY(!find(u"Type a name or a PID to search"_s));
        click(find(u"Memory"_s));
        QTRY_VERIFY(find(u"Memory composition"_s));
        click(find(u"CPU"_s));
        QTRY_VERIFY(find(u"Up time"_s));
        click(button(u"See more"_s));
        QTRY_VERIFY(find(u"Logical processors"_s));
        click(find(u"Logical processors"_s));
        QTRY_VERIFY(find(u"% Utilization over 60 seconds"_s));
        shoot(u"logical"_s);
        m_application->show(u"performance/memory"_s);
        QTRY_VERIFY(find(u"Memory composition"_s));
        // The ways of drawing the processor are only for it.
        click(button(u"See more"_s));
        QTRY_VERIFY(find(u"Copy"_s));
        QVERIFY(!find(u"Logical processors"_s));
        QVERIFY(!find(u"Overall utilization"_s));
        QVERIFY(!find(u"Show kernel times"_s));
        shoot(u"memory-menu"_s);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(!find(u"Copy"_s));
        m_application->show(u"processes"_s);
        QTRY_VERIFY(find(u"Status"_s));
        m_application->show(u"no-such-page"_s);
        QVERIFY(find(u"Status"_s));
    }

    void details()
    {
        QProcess process;
        process.start(u"sleep"_s, {u"97.6"_s});
        QVERIFY(process.waitForStarted());
        QTRY_VERIFY(knows(process.processId()));
        // Straight to it, among all the others.
        m_application->show(u"details/%1"_s.arg(process.processId()));
        QTRY_VERIFY(find(u"User name"_s));
        const QVariantMap chosen = m_application->details().selection();
        QCOMPARE(chosen[u"pid"_s].toLongLong(), process.processId());
        QCOMPARE(chosen[u"name"_s], u"sleep"_s);
        QTRY_VERIFY(find(QString::number(process.processId())));
        shoot(u"details"_s);

        click(find(QString::number(process.processId())), Qt::RightButton);
        QTRY_VERIFY(find(u"Set affinity"_s));
        shoot(u"details-menu"_s);
        click(find(u"Set priority"_s));
        QTRY_VERIFY(find(u"Below normal"_s));
        shoot(u"details-priority"_s);
        click(find(u"Below normal"_s));
        QTRY_VERIFY(find(u"Change priority"_s));
        click(find(u"Change priority"_s));
        QTRY_COMPARE(getpriority(PRIO_PROCESS, process.processId()), 5);

        click(find(QString::number(process.processId())), Qt::RightButton);
        QTRY_VERIFY(find(u"Set affinity"_s));
        click(find(u"Set affinity"_s));
        QTRY_VERIFY(find(u"All processors"_s));
        shoot(u"affinity"_s);
        // None at all is not possible.
        click(find(u"All processors"_s));
        QTRY_VERIFY(!button(u"OK"_s)->isEnabled());
        click(find(u"CPU 0"_s));
        QTRY_VERIFY(button(u"OK"_s)->isEnabled());
        click(button(u"OK"_s));
        cpu_set_t set;
        QTRY_VERIFY(sched_getaffinity(process.processId(), sizeof set, &set) == 0 && CPU_COUNT(&set) == 1 && CPU_ISSET(0, &set));

        // The columns, one by one or all of them.
        click(find(u"Architecture"_s), Qt::RightButton);
        QTRY_VERIFY(find(u"Hide column"_s));
        click(find(u"Hide column"_s));
        QTRY_VERIFY(!find(u"Architecture"_s));
        click(button(u"See more"_s));
        QTRY_VERIFY(find(u"Select columns"_s));
        click(find(u"Select columns"_s));
        QTRY_VERIFY(find(u"Session ID"_s));
        shoot(u"select-columns"_s);
        click(find(u"Session ID"_s));
        click(button(u"OK"_s));
        QTRY_VERIFY(!button(u"OK"_s));
        QTRY_VERIFY(find(u"Session ID"_s));

        // This page always asks first.
        QCOMPARE(m_application->details().selection()[u"pid"_s].toLongLong(), process.processId());
        QTest::keyClick(m_window, Qt::Key_Delete);
        QTRY_VERIFY(find(u"End process"_s));
        QCOMPARE(process.state(), QProcess::Running);
        click(find(u"End process"_s));
        QTRY_COMPARE(process.state(), QProcess::NotRunning);
        QTRY_VERIFY(m_application->details().selection().isEmpty());
    }

    void signalsMenu()
    {
        QProcess process;
        process.start(u"sleep"_s, {u"96.5"_s});
        QVERIFY(process.waitForStarted());
        QTRY_VERIFY(knows(process.processId()));
        const QString pid = QString::number(process.processId());
        m_application->show(u"details/"_s + pid);
        const auto choose = [&](const QString &signal) {
            QTRY_VERIFY(find(pid));
            click(find(pid), Qt::RightButton);
            QTRY_VERIFY(find(u"Send signal"_s));
            QCOMPARE(m_application->details().selection()[u"pid"_s].toLongLong(), process.processId());
            click(find(u"Send signal"_s));
            QTRY_VERIFY(find(signal));
            shoot(u"signals"_s);
            click(find(signal));
        };
        choose(u"SIGSTOP – suspend"_s);
        QTRY_VERIFY(find(u"Do you want to send SIGSTOP to “sleep”?"_s));
        shoot(u"signal-asks"_s);
        QVERIFY(!isSuspended(process.processId()));
        click(button(u"Send signal"_s));
        QTRY_VERIFY(isSuspended(process.processId()));
        QTRY_VERIFY(!button(u"Send signal"_s));

        // There is nothing to ask about this one.
        choose(u"SIGCONT – resume"_s);
        QTRY_VERIFY(!isSuspended(process.processId()));
        QVERIFY(!button(u"Send signal"_s));

        choose(u"SIGHUP – hang up, or read its settings again"_s);
        QTRY_VERIFY(button(u"Send signal"_s));
        click(button(u"Send signal"_s));
        QTRY_COMPARE(process.state(), QProcess::NotRunning);
        QCOMPARE(process.exitCode(), SIGHUP);
        m_application->show(u"processes"_s);
    }

    /** What applies to a whole application, which is done by systemd. */
    void priority()
    {
        // In scripts/sandbox.sh the bus is another one, and so the applications cannot really change.
        if (qEnvironmentVariableIsEmpty("TASKMANAGER_SANDBOX") || !qEnvironmentVariableIsEmpty("SANDBOX_REAL")) {
            QSKIP("Only in the throwaway session");
        }
        QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"manager"_s);
        FakeManager manager;
        QVERIFY(bus.registerVirtualObject(u"/org/freedesktop/systemd1"_s, &manager));
        QVERIFY(bus.registerService(u"org.freedesktop.systemd1"_s));

        m_application->show(u"processes"_s);
        QTRY_VERIFY(find(u"windowtest"_s) || m_application->processes().rowCount() > 1);
        clickRow(1);
        const QVariantMap chosen = m_application->processes().selection();
        if (!chosen[u"canPrioritize"_s].toBool()) {
            QSKIP("It was not started from an application");
        }
        const QStringList units = chosen[u"units"_s].toStringList();
        QCOMPARE(units.size(), 1);
        QCOMPARE(chosen[u"priority"_s], int(DetailsModel::Normal));

        const auto choose = [&](const QString &priority, bool fromButton) {
            if (fromButton) {
                click(button(u"Priority"_s));
            } else {
                clickRow(1, Qt::RightButton);
                QTRY_VERIFY(find(u"Set priority"_s));
                click(find(u"Set priority"_s));
            }
            QTRY_VERIFY(find(priority));
            shoot(fromButton ? u"priority-button"_s : u"priority"_s);
            click(find(priority));
            QTRY_VERIFY(!find(priority));
        };
        choose(u"High"_s, false);
        QTRY_COMPARE(manager.calls, QStringList{units.first() + u" CPUWeight=1000 IOWeight=1000"_s});
        manager.calls.clear();
        choose(u"Low"_s, true);
        QTRY_COMPARE(manager.calls, QStringList{units.first() + u" CPUWeight=10 IOWeight=10"_s});
        manager.calls.clear();
        choose(u"Lowest (only spare CPU time)"_s, true);
        QTRY_COMPARE(manager.calls, QStringList{units.first() + u" CPUWeight=0 IOWeight=1"_s});
        manager.calls.clear();
        choose(u"Normal"_s, false); // it already has it
        QTest::qWait(200);
        QCOMPARE(manager.calls, QStringList());

        QVERIFY(bus.unregisterService(u"org.freedesktop.systemd1"_s));
        bus.unregisterObject(u"/org/freedesktop/systemd1"_s);
    }

    /** The search box is the same for all the pages. */
    void searchEverywhere()
    {
        m_application->show(u"processes"_s);
        QTest::keyClick(m_window, Qt::Key_F, Qt::ControlModifier);
        for (const char letter : {'q', 'q', 'q', 'q'}) {
            QTest::keyClick(m_window, letter);
        }
        for (const QString &page : {u"details"_s, u"users"_s, u"startup"_s, u"history"_s, u"services"_s, u"processes"_s}) {
            m_application->show(page);
            QTRY_VERIFY2(find(u"Nothing matches “qqqq”"_s), qPrintable(page));
        }
        click(button(u"Clear the search"_s));
        QTRY_VERIFY(!find(u"Nothing matches “qqqq”"_s));
    }

    /** What is in them depends on where the test runs, but they have to open. */
    void otherPages()
    {
        m_application->show(u"users"_s);
        QTRY_VERIFY(find(u"User"_s));
        QVERIFY(button(u"Manage user accounts"_s)->isEnabled());
        QVERIFY(!button(u"Disconnect"_s)->isEnabled());
        // Where the session is not known there is nobody to open.
        if (table()->property("count").toInt() > 0) {
            clickRow(0); // there are no titles here
            QTest::keyClick(m_window, Qt::Key_Right);
            QTRY_VERIFY(table()->property("count").toInt() > 1);
        }
        shoot(u"users"_s);
        m_application->show(u"startup"_s);
        QTRY_VERIFY(find(u"Startup impact"_s));
        QVERIFY(!button(u"Enable"_s)->isEnabled());
        QVERIFY(!button(u"Disable"_s)->isEnabled());
        QVERIFY(!button(u"Run new task"_s));
        shoot(u"startup"_s);
        m_application->show(u"services"_s);
        QTRY_VERIFY(find(u"Group"_s));
        QVERIFY(!button(u"Start"_s)->isEnabled());
        shoot(u"services"_s);
        click(find(u"Group"_s), Qt::RightButton);
        QTRY_VERIFY(texts(u"Description"_s).size() == 2);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(texts(u"Description"_s).size() == 1);
    }

    /** With the dialog of KDE. Where the test runs, the folder of the settings is not the real one. */
    void addsToStartup()
    {
        m_application->show(u"startup"_s);
        QTRY_VERIFY(find(u"Startup time"_s));
        const int count = table()->property("count").toInt();
        click(button(u"Add an app"_s));
        QDialog *dialog = nullptr;
        QTRY_VERIFY((dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())));
        QVERIFY(dialog->inherits("KOpenWithDialog"));
        QVERIFY(QTest::qWaitForWindowExposed(dialog));
        if (const QString folder = qEnvironmentVariable("WINDOWTEST_SHOTS"); !folder.isEmpty()) {
            QTest::qWait(500);
            dialog->grab().save(folder + "/startup-add.png"_L1);
        }
        auto command = dialog->findChild<QLineEdit *>();
        QVERIFY(command);
        command->setText(u"sleep 98.6"_s);
        dialog->accept();
        QTRY_VERIFY(!QApplication::activeModalWidget());
        QTRY_VERIFY(find(u"sleep"_s));
        QCOMPARE(table()->property("count").toInt(), count + 1);
        QVERIFY(button(u"Disable"_s)->isEnabled());
        click(find(u"sleep"_s), Qt::RightButton);
        QTRY_VERIFY(find(u"Remove from startup"_s));
        shoot(u"startup-menu"_s);
        // The wastebasket needs it, and a container may not have it.
        QVERIFY(QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)));
        click(find(u"Remove from startup"_s));
        QTRY_COMPARE(table()->property("count").toInt(), count); // the row may still be there, unseen, to be used again
        QVERIFY(!button(u"Disable"_s)->isEnabled());
    }

    void history()
    {
        m_application->show(u"history"_s);
        QTRY_VERIFY(find(u"CPU time"_s));
        QTRY_VERIFY(m_application->history().isActive());
        click(button(u"See more"_s));
        QTRY_VERIFY(find(u"Show history for all processes"_s));
        click(find(u"Show history for all processes"_s));
        QTRY_VERIFY(m_application->history().showsAllProcesses());
        QTRY_VERIFY(!texts(u"system accounts. The network is only counted while Task Manager is open."_s).isEmpty());
        shoot(u"history"_s);
        click(button(u"Delete usage history"_s));
        QTRY_VERIFY(find(u"Delete usage history?"_s));
        shoot(u"history-delete"_s);
        click(button(u"Delete"_s));
        QTRY_COMPARE(m_application->history().since(), QDate::currentDate());
        QTRY_VERIFY(!find(u"Delete usage history?"_s));
        // It is only counted by whoever is looking at it.
        m_application->show(u"processes"_s);
        QTRY_VERIFY(!m_application->history().isActive());
    }

    void settings()
    {
        m_application->show(u"settings"_s);
        QTRY_VERIFY(find(u"App theme"_s));
        QVERIFY(!find(u"Always on top"_s));

        // The colours, there and back.
        click(find(u"App theme"_s));
        const auto ink = [this] {
            return find(u"App theme"_s)->property("color").value<QColor>().lightnessF();
        };
        QTRY_VERIFY(find(u"Dark"_s));
        click(find(u"Dark"_s));
        QTRY_VERIFY(ink() > 0.5);
        shoot(u"settings-dark"_s);
        click(find(u"Light"_s));
        QTRY_VERIFY(ink() < 0.5);
        shoot(u"settings-light"_s);
        click(find(u"Use system setting"_s));
        click(find(u"App theme"_s));
        QTRY_VERIFY(!find(u"Dark"_s));

        const auto choose = [this](const QString &current, const QString &wanted) {
            click(comboBox(current));
            QTRY_VERIFY(find(wanted));
            shoot(u"settings-list-"_s + wanted);
            click(find(wanted));
            QTRY_VERIFY(comboBox(wanted));
            QTRY_VERIFY(!find(current));
        };
        choose(u"Normal"_s, u"High"_s);
        m_application->show(u"performance/memory"_s);
        QTRY_VERIFY(find(u"30 seconds"_s));
        m_application->show(u"settings"_s);
        choose(u"High"_s, u"Paused"_s);
        // Nothing moves until it is asked for.
        QTest::qWait(700);
        QSignalSpy moves(&m_application->processes(), &TableModel::updated);
        m_application->show(u"processes"_s);
        QTest::qWait(700);
        moves.clear();
        QTest::qWait(1200);
        QCOMPARE(moves.size(), 0);
        QTest::keyClick(m_window, Qt::Key_F5);
        QTRY_COMPARE(moves.size(), 1);
        m_application->show(u"settings"_s);
        choose(u"Paused"_s, u"Normal"_s);

        click(find(u"Other options"_s));
        QTRY_VERIFY(find(u"Show full account name"_s));
        click(find(u"Show full account name"_s));
        m_application->show(u"details"_s);
        QTRY_VERIFY(!texts(u"@"_s + QSysInfo::machineHostName()).isEmpty());
        m_application->show(u"settings"_s);
        click(find(u"Show full account name"_s));
        shoot(u"settings-other"_s);
        click(find(u"Other options"_s));
        QTRY_VERIFY(!find(u"Show full account name"_s));
    }

    /** Only where there are windows that somebody manages: in scripts/sandbox.sh. */
    void windowBehaviour()
    {
        m_application->show(u"settings/window"_s);
        QTRY_VERIFY(find(u"Always on top"_s));
        // Without a tray it could not be found again.
        QCOMPARE(find(u"Hide when minimized"_s)->isEnabled(), m_application->tray().isAvailable());
        const WindowList &windows = m_application->windows();
        if (!windows.isAvailable()) {
            QSKIP("There is no list of windows");
        }
        QVERIFY(!windows.isOursAbove());
        click(find(u"Always on top"_s));
        QTRY_VERIFY(windows.isOursAbove());
        // The next one has to be put there too.
        m_window->hide();
        QTest::qWait(300);
        QVERIFY(!m_window->isExposed()); // this is what stops the readings
        QVERIFY(!m_application->processes().isActive());
        m_application->show(u"processes"_s);
        QTRY_VERIFY(m_application->processes().isActive());
        QTRY_VERIFY(windows.isOursAbove());
        // With the window out of sight there is no reason to read the processes, but they are there when it is back.
        QTRY_VERIFY(m_window->isExposed());
        m_window->showMinimized();
        QTRY_VERIFY(!m_window->isExposed());
        QTest::qWait(300); // for what was already being read
        QSignalSpy updated(&m_application->processes(), &TableModel::updated);
        const int rows = m_application->processes().rowCount();
        QTest::qWait(1500);
        QCOMPARE(updated.size(), 0);
        QCOMPARE(m_application->processes().rowCount(), rows);
        m_application->show();
        QTRY_VERIFY(updated.size() >= 2);

        m_application->show(u"settings/window"_s);
        QTRY_VERIFY(find(u"Always on top"_s));
        click(find(u"Always on top"_s));
        QTRY_VERIFY(!windows.isOursAbove());

        if (!m_application->tray().isAvailable()) {
            qInfo("There is no tray");
        } else {
            const auto comesBack = [this] {
                QTRY_VERIFY(!m_window->isVisible());
                QTest::qWait(300); // the list of windows has to see it go
                Q_EMIT m_application->tray().openRequested();
                QTRY_VERIFY(m_window->isVisible());
                QVERIFY(QTest::qWaitForWindowExposed(m_window));
                QCOMPARE(m_window->visibility(), QWindow::Windowed);
                QTest::qWait(300);
            };
            click(find(u"Hide when minimized"_s));
            click(button(u"Minimize"_s));
            comesBack();
            m_window->showMinimized(); // as from the panel
            comesBack();
            click(find(u"Minimize on use"_s));
            QMetaObject::invokeMethod(const_cast<WindowList *>(&windows), "switched");
            comesBack();
            click(find(u"Minimize on use"_s));
            click(find(u"Hide when minimized"_s));
        }
    }

    void trayPicture()
    {
        // The bar grows from the bottom.
        const auto blue = [](const QImage &image, int y) {
            return image.pixelColor(image.width() / 2, y).blue() > 0xc0;
        };
        const QImage half = Tray::picture(0.5, 32);
        QVERIFY(blue(half, 24));
        QVERIFY(!blue(half, 8));
        QVERIFY(!blue(Tray::picture(0, 32), 24));
        QVERIFY(blue(Tray::picture(1, 32), 8));
        if (const QString folder = qEnvironmentVariable("WINDOWTEST_SHOTS"); !folder.isEmpty()) {
            for (const int load : {5, 50, 100}) {
                QVERIFY(Tray::picture(load / 100.0, 64).save(folder + u"/tray-%1.png"_s.arg(load)));
            }
        }
    }

    void sizes()
    {
        for (const QSize size : {QSize(480, 380), QSize(1600, 1100), QSize(960, 620)}) {
            m_window->resize(size);
            for (const QString &page :
                 {u"processes"_s, u"performance/cpu"_s, u"startup"_s, u"users"_s, u"details"_s, u"services"_s, u"history"_s, u"settings/window"_s}) {
                m_application->show(page);
                QTest::qWait(50);
                shoot(u"%1-%2"_s.arg(page.section(u'/', 0, 0)).arg(size.width()));
            }
            // However short it is, the one of the page that is open is seen whole, above Settings.
            const auto bottom = [this](const QString &text) {
                const QQuickItem *item = button(text);
                return item->mapToScene(QPointF(0, item->height())).y();
            };
            QVERIFY(bottom(u"Services"_s) <= bottom(u"Settings"_s) - button(u"Settings"_s)->height());
            QVERIFY(bottom(u"Settings"_s) <= size.height());
        }
    }

    void navigation()
    {
        click(button(u"Open the navigation bar"_s));
        QTRY_VERIFY(find(u"App history"_s));
        click(button(u"App history"_s));
        QTRY_VERIFY(find(u"Delete usage history"_s));
        shoot(u"navigation"_s);
        m_application->show(u"processes"_s);
        click(button(u"Close the navigation bar"_s));
        QTRY_VERIFY(!find(u"App history"_s));
    }

    /** Breeze is where KDE looks for what a theme does not have, so with its names any theme does. */
    void icons()
    {
        QStringList names;
        for (const QString &page : {u"processes"_s, u"performance"_s, u"history"_s, u"startup"_s, u"users"_s, u"details"_s, u"services"_s, u"settings"_s}) {
            m_application->show(page);
            QTest::qWait(50);
            collectIcons(m_window->contentItem(), names);
        }
        names.removeDuplicates();
        QVERIFY2(names.contains(u"system-run"_s) && names.contains(u"view-history"_s), qPrintable(names.join(u' ')));

        const QStringList paths = QIcon::themeSearchPaths();
        const QString theme = QIcon::themeName();
        const auto restore = qScopeGuard([&] {
            QIcon::setThemeSearchPaths(paths);
            QIcon::setThemeName(theme);
        });
        QIcon::setThemeSearchPaths({u"/usr/share/icons"_s}); // without a desktop, Qt does not know where they are
        QIcon::setThemeName(u"breeze"_s);
        names.removeIf([](const QString &name) {
            return QIcon::hasThemeIcon(name);
        });
        QCOMPARE(names, QStringList());
    }

private:
    /** Those that are drawn in one colour, and those of the buttons. The ones of the programs are theirs. */
    static void collectIcons(QQuickItem *item, QStringList &names)
    {
        const QString name = item->inherits("Icon") && item->property("isMask").toBool() ? item->property("source").toString()
                                                                                       : QQmlProperty::read(item, u"icon.name"_s).toString();
        if (!name.isEmpty()) {
            names.append(name);
        }
        for (QQuickItem *child : item->childItems()) {
            collectIcons(child, names);
        }
    }
    static void collect(QQuickItem *item, const std::function<bool(QQuickItem *)> &visit, bool &done)
    {
        if (done || !item->isVisible()) {
            return;
        }
        done = visit(item);
        for (QQuickItem *child : item->childItems()) {
            collect(child, visit, done);
        }
    }
    /** The visible text that is exactly this one. */
    QQuickItem *find(const QString &text) const
    {
        QQuickItem *result = nullptr;
        bool done = false;
        collect(
            m_window->contentItem(),
            [&](QQuickItem *item) {
                result = item->inherits("QQuickText") && item->property("text") == text ? item : nullptr;
                return result != nullptr;
            },
            done);
        return result;
    }
    static bool isSuspended(qint64 pid)
    {
        QFile file(u"/proc/%1/stat"_s.arg(pid));
        const QByteArray stat = file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        return stat.sliced(stat.lastIndexOf(')') + 1).simplified().startsWith('T');
    }
    /** The computer is only read every second. */
    bool knows(qint64 pid) const
    {
        m_application->show(u"details"_s);
        const DetailsModel &details = m_application->details();
        for (int i = 0; i < details.rowCount(); ++i) {
            if (details.index(i).data(int(DetailsModel::ColumnRole) + int(DetailsModel::Pid)).toLongLong() == pid) {
                return true;
            }
        }
        return false;
    }
    QVariantList selectedPids() const
    {
        return m_application->processes().selection()[u"pids"_s].toList();
    }
    /** @param row below the title of the first section */
    void clickRow(int row, Qt::MouseButton which = Qt::LeftButton)
    {
        clickAt(table()->mapToScene(QPointF(80, 42 + 30 * (row - 0.5))).toPoint(), which);
    }
    /** The one of the page that is open. */
    QQuickItem *table() const
    {
        QQuickItem *list = nullptr;
        bool done = false;
        collect(
            m_window->contentItem(),
            [&](QQuickItem *item) {
                list = item->objectName() == "table"_L1 ? item : nullptr;
                return list != nullptr;
            },
            done);
        return list;
    }
    QStringList texts(const QString &ending) const
    {
        QStringList result;
        bool done = false;
        collect(
            m_window->contentItem(),
            [&](QQuickItem *item) {
                const QString text = item->inherits("QQuickText") ? item->property("text").toString() : QString();
                if (text.endsWith(ending)) {
                    result << text;
                }
                return false;
            },
            done);
        return result;
    }
    QQuickItem *button(const QString &text) const
    {
        QQuickItem *result = nullptr;
        bool done = false;
        collect(
            m_window->contentItem(),
            [&](QQuickItem *item) {
                result = item->inherits("QQuickAbstractButton") && item->property("text") == text ? item : nullptr;
                return result != nullptr;
            },
            done);
        return result;
    }
    /** The one that shows this text, which each style draws in its own way. */
    QQuickItem *comboBox(const QString &text) const
    {
        QQuickItem *result = nullptr;
        bool done = false;
        collect(
            m_window->contentItem(),
            [&](QQuickItem *item) {
                result = item->inherits("QQuickComboBox") && item->property("displayText") == text ? item : nullptr;
                return result != nullptr;
            },
            done);
        return result;
    }
    /** With WINDOWTEST_SHOTS=<folder>, to look at what cannot be seen without clicking. */
    void shoot(const QString &name) const
    {
        const QString folder = qEnvironmentVariable("WINDOWTEST_SHOTS");
        if (!folder.isEmpty()) {
            QTest::qWait(600); // for the animations
            QVERIFY(m_window->grabWindow().save(folder + u'/' + name + u".png"_s));
        }
    }
    void click(QQuickItem *item, Qt::MouseButton which = Qt::LeftButton)
    {
        QVERIFY(item);
        // What has just been opened is not in its place until the next frame.
        const QPointer<QQuickItem> target = item;
        QSignalSpy placed(m_window, &QQuickWindow::afterAnimating);
        m_window->update();
        placed.wait(500);
        QVERIFY(target);
        clickAt(item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint(), which);
    }
    void clickAt(const QPoint &point, Qt::MouseButton which)
    {
        QTest::mouseMove(m_window, point);
        QTest::mouseClick(m_window, which, Qt::NoModifier, point);
        QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 20);
    }
    std::unique_ptr<Application> m_application;
    QQuickWindow *m_window = nullptr;
};

QTEST_MAIN(WindowTest)
#include "windowtest.moc"
