#include "application.h"

#include "captionglyph.h"
#include "graph.h"
#include "sampler.h"
#include "windowframe.h"

#include <KLocalizedQmlContext>
#include <QEvent>
#include <QQuickWindow>

using namespace Qt::StringLiterals;

Application::Application(QObject *parent)
    : QObject(parent)
    , m_sampler(new Sampler)
{
    constexpr auto uri = "org.taskmanager.core";
    qRegisterMetaType<SnapshotPtr>();
    qmlRegisterSingletonInstance(uri, 1, 0, "Processes", &m_processes);
    qmlRegisterSingletonInstance(uri, 1, 0, "Users", &m_users);
    qmlRegisterSingletonInstance(uri, 1, 0, "Details", &m_details);
    qmlRegisterSingletonInstance(uri, 1, 0, "Startup", &m_startup);
    qmlRegisterSingletonInstance(uri, 1, 0, "Services", &m_services);
    // Not "History", which is one of the lines of a graph.
    qmlRegisterSingletonInstance(uri, 1, 0, "AppHistory", &m_history);
    qmlRegisterSingletonInstance(uri, 1, 0, "ServiceManager", &m_manager);
    qmlRegisterSingletonInstance(uri, 1, 0, "Performance", &m_performance);
    qmlRegisterSingletonInstance(uri, 1, 0, "Actions", &m_actions);
    qmlRegisterSingletonInstance(uri, 1, 0, "Settings", &m_settings);
    qmlRegisterSingletonInstance(uri, 1, 0, "Windows", &m_windows);
    qmlRegisterSingletonInstance(uri, 1, 0, "Appearance", &m_appearance);
    qmlRegisterSingletonInstance(uri, 1, 0, "Pace", &m_pace);
    qmlRegisterSingletonInstance(uri, 1, 0, "Tray", &m_tray);
    qmlRegisterSingletonInstance(uri, 1, 0, "AppChooser", &m_chooser);
    qmlRegisterUncreatableType<ProcessModel>(uri, 1, 0, "ProcessModel", u"For its enumerations"_s);
    qmlRegisterUncreatableType<DetailsModel>(uri, 1, 0, "DetailsModel", u"For its enumerations"_s);
    qmlRegisterUncreatableType<TaskActions>(uri, 1, 0, "TaskActions", u"For its enumerations"_s);
    qmlRegisterUncreatableType<StartupModel>(uri, 1, 0, "StartupModel", u"For its enumerations"_s);
    qmlRegisterUncreatableType<HistoryModel>(uri, 1, 0, "HistoryModel", u"For its enumerations"_s);
    qmlRegisterUncreatableType<ServicesModel>(uri, 1, 0, "ServicesModel", u"For its enumerations"_s);
    qmlRegisterUncreatableType<Resource>(uri, 1, 0, "Resource", u"Comes from Performance"_s);
    qmlRegisterAnonymousType<History>(uri, 1);
    qmlRegisterType<Graph>(uri, 1, 0, "Graph");
    qmlRegisterType<CaptionGlyph>(uri, 1, 0, "CaptionGlyph");
    qmlRegisterType<WindowFrame>(uri, 1, 0, "WindowFrame");
    KLocalization::setupLocalizedContext(&m_engine);

    // Reading the whole of /proc takes some milliseconds, which would be seen in the animations.
    m_thread.setObjectName(u"sampler"_s);
    m_sampler->moveToThread(&m_thread);
    connect(&m_thread, &QThread::started, m_sampler, &Sampler::start);
    const auto tables = std::initializer_list<TableModel *>{&m_processes, &m_users, &m_details, &m_startup, &m_services, &m_history};
    for (TableModel *table : tables) {
        table->setActive(false); // until its page is opened
        connect(m_sampler, &Sampler::sampled, table, &TableModel::setSnapshot);
    }
    connect(&m_manager, &Services::changed, &m_services, [this] {
        m_services.setServices(m_manager.list());
    });
    connect(&m_manager, &Services::failed, &m_actions, &TaskActions::failed);
    connect(&m_startup, &StartupModel::failed, &m_actions, &TaskActions::failed);
    connect(&m_chooser, &AppChooser::chosen, &m_startup, &StartupModel::add);
    m_startup.askBiosTime();
    connect(m_sampler, &Sampler::sampled, &m_performance, &Performance::setSnapshot);
    connect(m_sampler, &Sampler::sampled, &m_tray, &Tray::setSnapshot);
    connect(&m_pace, &Pace::intervalChanged, m_sampler, &Sampler::setInterval);
    connect(&m_pace, &Pace::powerShownChanged, m_sampler, &Sampler::setPowerShown);
    connect(&m_pace, &Pace::refresh, m_sampler, &Sampler::sample);
    connect(&m_health, &DiskHealth::changed, &m_performance, [this] {
        m_performance.setHealth(m_health.states());
    });
    m_health.start();
}

Application::~Application()
{
    if (QQuickWindow *window = this->window()) {
        window->removeEventFilter(this); // it goes after what the filter uses
    }
    // In its thread, and while that one still has events: it has a program to stop.
    const auto stop = [this] {
        delete m_sampler;
    };
    if (m_thread.isRunning()) {
        QMetaObject::invokeMethod(m_sampler, stop, Qt::BlockingQueuedConnection);
        m_thread.quit();
        m_thread.wait();
    } else {
        stop();
    }
}

bool Application::load()
{
    // The picture where Qt puts all the icons together is as large as the window, or twice, and in memory
    // it is 16 MB or more. Here there are only a few dozens, and small.
    static constexpr const char *sizes[] = {"QSG_ATLAS_WIDTH", "QSG_ATLAS_HEIGHT"};
    for (const char *size : sizes) {
        qputenv(size, "1024");
    }
    m_engine.loadFromModule("org.taskmanager.ui", "Main");
    if (m_engine.rootObjects().isEmpty()) {
        return false;
    }
    // Once it is made, what is started from here does not have to inherit it.
    connect(window(), &QQuickWindow::sceneGraphInitialized, this, [] {
        for (const char *size : sizes) {
            qunsetenv(size);
        }
    });
    const auto update = [this] {
        m_processes.setWindows(m_windows.windows(), m_windows.isAvailable());
        m_users.setWindows(m_windows.windows(), m_windows.isAvailable());
    };
    connect(&m_windows, &WindowList::changed, this, update);
    update();
    window()->installEventFilter(this);
    m_thread.start();
    return true;
}

bool Application::eventFilter(QObject *object, QEvent *event)
{
    // KWin says so when it is minimised or in another virtual desktop, and nobody needs it when it is hidden.
    if (event->type() == QEvent::Expose) {
        const bool exposed = static_cast<QWindow *>(object)->isExposed();
        QMetaObject::invokeMethod(m_sampler, [sampler = m_sampler, exposed] {
            sampler->setWatched(exposed);
        });
    }
    return QObject::eventFilter(object, event);
}

QQuickWindow *Application::window() const
{
    return m_engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(m_engine.rootObjects().constFirst());
}

const ProcessModel &Application::processes() const
{
    return m_processes;
}

const DetailsModel &Application::details() const
{
    return m_details;
}

HistoryModel &Application::history()
{
    return m_history;
}

Tray &Application::tray()
{
    return m_tray;
}

const WindowList &Application::windows() const
{
    return m_windows;
}

void Application::show(const QString &page)
{
    QQuickWindow *window = this->window();
    if (!page.isEmpty()) {
        QMetaObject::invokeMethod(window, "open", Q_ARG(QString, page));
    }
    QMetaObject::invokeMethod(window, "bring");
}
