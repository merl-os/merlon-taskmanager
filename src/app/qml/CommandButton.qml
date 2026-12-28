import QtQuick
import QtQuick.Controls as QQC2

/** One of those at the top of each page: icon and text. */
QQC2.ToolButton {
    id: button

    /** Only the icon, where there is no room for the text. */
    property bool compact: false

    // With only the icon, the style makes it narrow.
    Binding on implicitWidth {
        value: 40
        when: button.compact
    }
    implicitHeight: 36
    focusPolicy: Qt.TabFocus
    display: compact ? QQC2.AbstractButton.IconOnly : QQC2.AbstractButton.TextBesideIcon
    font.pointSize: Look.tableSize
    icon.width: 16
    icon.height: 16
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    Tip {
        text: button.text
        visible: button.compact && button.hovered
    }
}
