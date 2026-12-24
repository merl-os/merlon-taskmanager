#include "settings.h"

#include <KSharedConfig>
#include <QJSValue>

using namespace Qt::StringLiterals;

Settings::Settings(QObject *parent)
    : QObject(parent)
    , m_group(KSharedConfig::openConfig(u"taskmanagerrc"_s), u"View"_s)
{
}

QVariant Settings::value(const QString &key, const QVariant &otherwise) const
{
    // A list written in QML does not come as a list of strings.
    if (otherwise.metaType() == QMetaType::fromType<QJSValue>()) {
        const QStringList list = m_group.readEntry(key, otherwise.value<QJSValue>().toVariant().toStringList());
        return list;
    }
    return m_group.readEntry(key, otherwise);
}

void Settings::setValue(const QString &key, const QVariant &value)
{
    if (value.metaType() == QMetaType::fromType<QJSValue>()) {
        m_group.writeEntry(key, value.value<QJSValue>().toVariant().toStringList());
    } else {
        m_group.writeEntry(key, value);
    }
    m_group.syncNow();
}
