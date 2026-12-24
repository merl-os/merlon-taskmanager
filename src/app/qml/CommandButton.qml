import QtQuick
import QtQuick.Templates as T

/** One of those at the top of each page: icon and text, without a frame. */
T.AbstractButton {
    id: button

    property string glyph
    property bool compact: false

    implicitWidth: compact ? 40 : 11 + 18 + 9 + label.implicitWidth + 12
    implicitHeight: 36
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    opacity: enabled ? 1 : Look.disabled
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    background: Rectangle {
        radius: 4
        color: button.down ? Look.pressed : button.hovered || button.checked ? Look.hover : "transparent"
        border.width: button.visualFocus ? 2 : 0
        border.color: Look.ink
    }
    contentItem: Item {
        Glyph {
            x: 11
            anchors.verticalCenter: parent.verticalCenter
            implicitWidth: 18
            implicitHeight: 18
            name: button.glyph
        }
        Label {
            id: label
            x: 38
            anchors.verticalCenter: parent.verticalCenter
            visible: !button.compact
            text: button.text
            font.pointSize: Look.tableSize
        }
    }
    Tip {
        text: button.text
        visible: button.compact && button.hovered
    }
}
