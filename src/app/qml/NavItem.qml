import QtQuick
import QtQuick.Templates as T

/** An entry of the bar on the left. */
T.AbstractButton {
    id: item

    property string glyph
    property bool current: false
    property bool expanded: false

    implicitHeight: 38
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    background: Rectangle {
        radius: 4
        color: item.current ? Qt.alpha(Look.ink, item.hovered ? 0.07 : 0.05)
             : item.down ? Look.pressed : item.hovered ? Look.hover : "transparent"
        border.width: item.visualFocus ? 2 : 0
        border.color: Look.ink

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 3
            height: item.down ? 10 : 17
            radius: 1.5
            visible: item.current
            color: Look.accent
            Behavior on height {
                NumberAnimation { duration: 120 }
            }
        }
    }
    contentItem: Item {
        Glyph {
            x: 12
            anchors.verticalCenter: parent.verticalCenter
            implicitWidth: 18
            implicitHeight: 18
            name: item.glyph
        }
        Label {
            x: 55
            width: parent.width - x - 8
            anchors.verticalCenter: parent.verticalCenter
            visible: item.expanded
            text: item.text
        }
    }
    Tip {
        x: item.width + 6
        y: Math.round((item.height - height) / 2)
        text: item.text
        visible: item.hovered && !item.expanded
    }
}
