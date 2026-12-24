#include "appearance.h"

#include <KColorScheme>
#include <KColorSchemeManager>
#include <KColorSchemeModel>
#include <KConfigGroup>
#include <KSharedConfig>
#include <QEvent>
#include <QGuiApplication>
#include <QModelIndex>

using namespace Qt::StringLiterals;

Appearance::Appearance(QObject *parent)
    : QObject(parent)
{
    KColorSchemeManager::instance()->setAutosaveChanges(false); // it is kept with the rest of our settings
    qGuiApp->installEventFilter(this);
}

QString Appearance::theme() const
{
    return m_theme;
}

void Appearance::setTheme(const QString &theme)
{
    if (theme != m_theme) {
        m_theme = theme;
        apply();
        Q_EMIT themeChanged();
    }
}

QColor Appearance::accent() const
{
    return m_accent;
}

bool Appearance::eventFilter(QObject *watched, QEvent *event)
{
    // The desktop may have just turned into what we did not want, or into what we wanted.
    if (watched == qGuiApp && event->type() == QEvent::ApplicationPaletteChange) {
        QMetaObject::invokeMethod(this, &Appearance::apply, Qt::QueuedConnection);
    }
    return QObject::eventFilter(watched, event);
}

void Appearance::apply()
{
    const KSharedConfigPtr desktop = KSharedConfig::openConfig(u"kdeglobals"_s);
    desktop->reparseConfiguration();
    const bool dark = m_theme == "dark"_L1;
    const QColor window = KColorScheme(QPalette::Active, KColorScheme::Window, desktop).background().color();
    QString chosen;
    QColor accent;
    if ((dark || m_theme == "light"_L1) && dark != (window.lightnessF() < 0.5)) {
        // The other one of the pair, if the one of the desktop is one of two.
        const KConfigGroup general = desktop->group(u"General"_s);
        QString other = general.readEntry("ColorScheme");
        other.replace(dark ? "Light"_L1 : "Dark"_L1, dark ? "Dark"_L1 : "Light"_L1);
        const auto isThere = [](const QString &id) {
            return !id.isEmpty() && KColorSchemeManager::instance()->indexForSchemeId(id).row() > 0;
        };
        chosen = isThere(other) && other != general.readEntry("ColorScheme") ? other : dark ? u"BreezeDark"_s : u"BreezeLight"_s;
        accent = general.readEntry("AccentColor", QColor());
    }
    if (chosen != m_scheme) {
        m_scheme = chosen;
        auto manager = KColorSchemeManager::instance();
        manager->activateScheme(chosen.isEmpty() ? QModelIndex() : manager->indexForSchemeId(chosen));
    }
    if (accent != m_accent) {
        m_accent = accent;
        Q_EMIT accentChanged();
    }
}
