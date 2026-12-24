import QtQuick
import QtQuick.Templates as T
import org.taskmanager.core

/** An entry of the list of resources, with its small graph. */
T.AbstractButton {
    id: item

    required property Resource resource
    property bool current: false

    implicitHeight: resource.summary.length > 1 ? 73 : 63
    hoverEnabled: true
    focusPolicy: Qt.NoFocus
    text: resource.title

    background: Rectangle {
        anchors.fill: parent
        anchors.leftMargin: 3
        color: item.current ? Qt.alpha(Look.ink, item.hovered ? 0.07 : 0.05) : item.hovered ? Look.hover : "transparent"
        radius: 4
    }
    contentItem: Item {
        Graph {
            x: 13
            y: 10
            width: 64
            height: item.resource.summary.length > 1 ? 53 : 43
            history: item.resource.thumbnail
            line: Look.resource(item.resource.kind)
            frame: Qt.alpha(Look.ink, 0.42)
        }
        Column {
            x: 88
            y: 7
            width: parent.width - x - 4
            Label {
                width: parent.width
                font.pointSize: Look.font.pointSize * 1.14
                text: item.resource.title
            }
            Repeater {
                model: item.resource.summary
                Label {
                    required property string modelData
                    width: parent?.width ?? 0 // it has none while it is being removed
                    small: true
                    dim: true
                    text: modelData
                }
            }
        }
    }
}
