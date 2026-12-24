#pragma once

#include <QHash>
#include <QString>

#include <optional>

/** Names and icons for people. Tests replace it with their own. */
class AppCatalog
{
public:
    struct App {
        QString id;
        QString name;
        QString icon;
        bool hidden = false; ///< not in the menu: something that works in the background
    };
    virtual ~AppCatalog() = default;

    /** @param id that of the .desktop file, with the extension or without it */
    virtual std::optional<App> app(const QString &id) const = 0;
    /** What systemd says that a service is; empty if it says nothing. */
    virtual QString description(const QString &unit, bool ofUser) const = 0;
    virtual QString user(uint uid) const = 0;
};

/** The ones installed in the system. */
class SystemCatalog : public AppCatalog
{
public:
    std::optional<App> app(const QString &id) const override;
    QString description(const QString &unit, bool ofUser) const override;
    QString user(uint uid) const override;

private:
    struct Units {
        QHash<QString, QString> descriptions;
        qint64 asked = 0; ///< ms, when they were read
    };
    void load(Units &units, bool ofUser) const;

    mutable QHash<QString, std::optional<App>> m_apps;
    mutable Units m_units[2];
};
