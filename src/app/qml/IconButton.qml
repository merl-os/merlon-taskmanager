import QtQuick
import QtQuick.Controls as QQC2

/** Only its icon; what it is called appears under the pointer. */
QQC2.ToolButton {
    id: button

    property int iconSize: 16
    /** Once it is used, what it is called only gets in the way of what it opens. */
    property bool used: false

    implicitWidth: 36
    implicitHeight: 32
    focusPolicy: Qt.TabFocus
    display: QQC2.AbstractButton.IconOnly
    icon.width: iconSize
    icon.height: iconSize
    onClicked: used = true
    onHoveredChanged: used = false
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    Tip {
        text: button.text
        visible: button.hovered && !button.down && !button.used
    }
}
