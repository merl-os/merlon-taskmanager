import QtQuick
import QtQuick.Templates as T

T.Menu {
    id: menu

    implicitWidth: Math.max(200, contentWidth + leftPadding + rightPadding)
    implicitHeight: contentHeight + topPadding + bottomPadding
    margins: 6
    padding: 3
    leftPadding: 4
    rightPadding: 4
    overlap: 4
    // As wide as its widest entry, which the template does not do by itself.
    contentWidth: {
        let widest = 0;
        for (let i = 0; i < count; ++i) {
            widest = Math.max(widest, itemAt(i)?.implicitWidth ?? 0);
        }
        return widest;
    }

    delegate: MenuItem {}
    contentItem: ListView {
        implicitHeight: contentHeight
        model: menu.contentModel
        interactive: false
        currentIndex: menu.currentIndex
    }
    background: Rectangle {
        radius: 8
        color: Look.raised
        border.width: 1
        border.color: Look.raisedLine

        // Soft shadow, in a few steps.
        Repeater {
            model: 6
            Rectangle {
                required property int index
                z: -1
                anchors.fill: parent
                anchors.margins: -index - 1
                anchors.topMargin: -index + 1
                anchors.bottomMargin: -index - 3
                radius: 8 + index
                color: "transparent"
                border.width: 1
                border.color: Qt.alpha("black", (Look.dark ? 0.16 : 0.07) * (1 - index / 6))
            }
        }
    }
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 90 }
    }
}
