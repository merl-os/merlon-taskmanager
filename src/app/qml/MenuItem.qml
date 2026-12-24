import QtQuick
import QtQuick.Templates as T

T.MenuItem {
    id: item

    /** Of an exclusive choice: a dot instead of a tick. */
    property bool exclusive: false

    implicitWidth: 34 + label.implicitWidth + 34
    // With the space around it, so that one that is hidden leaves none.
    implicitHeight: visible ? 32 : 0
    topInset: 1
    bottomInset: 1
    hoverEnabled: true
    font: Look.font

    background: Rectangle {
        radius: 4
        color: item.highlighted && item.enabled ? Look.hover : "transparent"
    }
    contentItem: Item {
        opacity: item.enabled ? 1 : Look.disabled
        Label {
            id: label
            x: 34
            width: parent.width - 34 - 24
            anchors.verticalCenter: parent.verticalCenter
            text: item.text
        }
    }
    indicator: Item {
        x: 10
        width: 16
        height: item.height
        Glyph {
            anchors.centerIn: parent
            implicitWidth: 16
            implicitHeight: 16
            visible: item.checked && !item.exclusive
            name: "checkmark"
        }
        Rectangle {
            anchors.centerIn: parent
            width: 5
            height: 5
            radius: 2.5
            visible: item.checked && item.exclusive
            color: Look.ink
        }
    }
    arrow: Glyph {
        x: item.width - width - 8
        y: (item.height - height) / 2
        implicitWidth: 14
        implicitHeight: 14
        visible: item.subMenu
        name: "chevron_right"
    }
}
