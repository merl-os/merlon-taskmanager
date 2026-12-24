#pragma once

#include <KConfigGroup>
#include <QObject>
#include <QVariant>

/** What the window remembers, in taskmanagerrc. */
class Settings : public QObject
{
    Q_OBJECT
public:
    explicit Settings(QObject *parent = nullptr);

    /** With the type of the default value. */
    Q_INVOKABLE QVariant value(const QString &key, const QVariant &otherwise) const;
    Q_INVOKABLE void setValue(const QString &key, const QVariant &value);

private:
    KConfigGroup m_group;
};
