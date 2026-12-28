#include "application.h"

#include <KAboutData>
#include <KCrash>
#include <KDBusService>
#include <KIconTheme>
#include <KLocalizedString>
#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    KIconTheme::initTheme();
    // With QApplication, the platform theme of Plasma chooses the style of the controls: that of the global theme.
    QApplication app(argc, argv);
    if (const QString style = QQuickStyle::name(); style.isEmpty() || style == "Fusion"_L1) {
        QQuickStyle::setStyle(u"org.kde.desktop"_s); // outside Plasma
    }

    // When running from the build directory, translations are not installed yet.
    const QDir buildLocale(QCoreApplication::applicationDirPath() + "/../locale"_L1);
    if (buildLocale.exists()) {
        KLocalizedString::addDomainLocaleDir("taskmanager", buildLocale.absolutePath());
    }
    KLocalizedString::setApplicationDomain("taskmanager");

    KAboutData about(u"taskmanager"_s, i18nc("@title application name", "Task Manager"), u"0.1.0"_s);
    about.setOrganizationDomain("plasmacenter");
    about.setDesktopFileName(u"taskmanager"_s);
    about.setLicense(KAboutLicense::GPL_V3, KAboutLicense::OrLaterVersions);
    KAboutData::setApplicationData(about);
    QApplication::setWindowIcon(QIcon::fromTheme(u"taskmanager"_s, QIcon(u":/qt/qml/org/taskmanager/ui/taskmanager.svg"_s)));
    KCrash::initialize();
    // It can be hidden, and still be there.
    QApplication::setQuitOnLastWindowClosed(false);
    // The window has round corners.
    QQuickWindow::setDefaultAlphaBuffer(true);

    QCommandLineParser parser;
    about.setupCommandLine(&parser);
    parser.addPositionalArgument(
        u"page"_s,
        i18nc("@info:shell",
              "Page to open: processes, performance, history, startup, users, details, services or settings, or one of its parts, such as performance/gpu"),
        u"[page]"_s);
    parser.addOption({u"screenshot"_s, i18nc("@info:shell", "Save a picture of the window to a file and quit"), u"file"_s});
    parser.addOption({u"after"_s, i18nc("@info:shell", "Seconds to wait before the picture"), u"seconds"_s, u"4"_s});
    parser.process(app);
    about.processCommandLine(&parser);

    // Other programs open a page with an address: "taskmanager:performance/cpu".
    const auto page = [](const QStringList &arguments) {
        QString page = arguments.value(0);
        if (page.startsWith("taskmanager:"_L1)) {
            page.remove(0, 12);
        }
        return page;
    };
    if (parser.isSet(u"screenshot"_s)) {
        Application application;
        if (!application.load()) {
            return 1;
        }
        application.show(page(parser.positionalArguments()));
        QTimer::singleShot(int(parser.value(u"after"_s).toDouble() * 1000), &app, [&] {
            QCoreApplication::exit(application.window()->grabWindow().save(parser.value(u"screenshot"_s)) ? 0 : 1);
        });
        return app.exec();
    }

    KDBusService service(KDBusService::Unique);
    Application application;
    if (!application.load()) {
        return 1;
    }
    QObject::connect(&service, &KDBusService::activateRequested, &application, [&](const QStringList &arguments) {
        application.show(page(arguments.mid(1)));
    });
    application.show(page(parser.positionalArguments()));
    return app.exec();
}
