import QtQuick
import org.kde.kirigami as Kirigami

/** An icon of the icon theme, in the colour of the text. The names are those of KDE, so that any theme has them. */
Kirigami.Icon {
    /** Such as "view-history" or "go-next-symbolic". */
    property string name

    implicitWidth: 16
    implicitHeight: 16
    source: name
    isMask: true
    color: Look.ink
}
