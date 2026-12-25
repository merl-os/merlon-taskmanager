#pragma once

#include "appcatalog.h"
#include "appchooser.h"
#include "appearance.h"
#include "detailsmodel.h"
#include "diskhealth.h"
#include "historymodel.h"
#include "pace.h"
#include "packages.h"
#include "performance.h"
#include "processmodel.h"
#include "services.h"
#include "servicesmodel.h"
#include "settings.h"
#include "startupmodel.h"
#include "taskactions.h"
#include "tray.h"
#include "windowlist.h"

#include <QQmlApplicationEngine>
#include <QThread>

class QQuickWindow;
class Sampler;

/** Puts the pieces together. Everything but the command line, so that the tests can use it too. */
class Application : public QObject
{
    Q_OBJECT
public:
    explicit Application(QObject *parent = nullptr);
    ~Application() override;

    /** @return false if the interface could not be loaded */
    bool load();
    QQuickWindow *window() const;
    const ProcessModel &processes() const;
    const DetailsModel &details() const;
    HistoryModel &history();
    Tray &tray();
    const WindowList &windows() const;
    /** Opens it, or brings it to the front, on this page if it is not empty. */
    void show(const QString &page = {});

    bool eventFilter(QObject *object, QEvent *event) override;

private:
    SystemCatalog m_catalog;
    Packages m_packages;
    ProcessModel m_processes{&m_catalog};
    ProcessModel m_users{&m_catalog, ProcessModel::ByUser};
    DetailsModel m_details{&m_catalog, &m_packages};
    StartupModel m_startup{Startup::standard(), &m_catalog, &m_packages};
    ServicesModel m_services;
    HistoryModel m_history{HistoryModel::standard(), &m_catalog};
    Services m_manager;
    Performance m_performance;
    TaskActions m_actions;
    Settings m_settings;
    Appearance m_appearance;
    Pace m_pace;
    Tray m_tray;
    AppChooser m_chooser;
    DiskHealth m_health;
    QQmlApplicationEngine m_engine;
    WindowList m_windows{&m_engine};
    QThread m_thread;
    Sampler *m_sampler;
};
