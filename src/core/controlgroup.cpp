#include "controlgroup.h"

#include <QStringList>

using namespace Qt::StringLiterals;

namespace
{
/** Undoes systemd's escaping: "geoclue\x2ddemo" is "geoclue-demo". */
QString unescape(const QString &text)
{
    QByteArray result;
    const QByteArray bytes = text.toUtf8();
    for (qsizetype i = 0; i < bytes.size(); ++i) {
        if (bytes[i] == '\\' && i + 3 < bytes.size() && bytes[i + 1] == 'x') {
            bool ok = false;
            const int code = bytes.sliced(i + 2, 2).toInt(&ok, 16);
            if (ok) {
                result += char(code);
                i += 3;
                continue;
            }
        }
        result += bytes[i];
    }
    return QString::fromUtf8(result);
}

/**
 * From https://systemd.io/DESKTOP_ENVIRONMENTS, where launcher and random are optional:
 *   app-<launcher>-<id>-<random>.scope
 *   app-<launcher>-<id>@<random>.service
 */
void readApplication(ControlGroup &group)
{
    // dbus-:1.5-org.kde.kwalletd6@0.service: an application that was started because another one
    // needed it.
    if (group.unit.startsWith("dbus-:"_L1) && group.unit.endsWith(".service"_L1)) {
        group.application = unescape(group.unit.section(u'-', 2).section(u'@', 0, 0));
        group.autostarted = true;
        return;
    }
    if (!group.unit.startsWith("app-"_L1)) {
        return;
    }
    const bool scope = group.unit.endsWith(".scope"_L1);
    QString name = group.unit.sliced(4, group.unit.lastIndexOf(u'.') - 4);
    if (const qsizetype at = name.indexOf(u'@'); at >= 0) {
        group.autostarted = QStringView(name).sliced(at + 1) == "autostart"_L1;
        name.truncate(at);
    }
    QStringList parts = name.split(u'-');
    if (scope && parts.size() > 1) {
        parts.removeLast();
    }
    // The dashes of the id are escaped, so what is left before the last one is the launcher.
    group.application = unescape(parts.last());
}
}

ControlGroup ControlGroup::parse(const QString &path)
{
    ControlGroup group;
    const QStringList parts = path.split(u'/', Qt::SkipEmptyParts);
    if (parts.isEmpty()) {
        return group;
    }
    group.manager = System;
    for (const QString &part : parts) {
        group.path += u'/' + part;
        if (part.endsWith(".slice"_L1)) {
            group.slice = part;
        } else if (group.manager == System && part.startsWith("user@"_L1) && part.endsWith(".service"_L1)) {
            // The user's own systemd: what matters is inside.
            group.manager = User;
            group.uid = part.sliced(5, part.size() - 5 - 8).toUInt();
            group.slice.clear();
        } else {
            group.unit = part;
            break;
        }
    }
    readApplication(group);
    return group;
}
