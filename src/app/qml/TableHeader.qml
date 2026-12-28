pragma ComponentBehavior: Bound

import QtQuick
import org.taskmanager.core

Item {
    id: header

    /** The Table it belongs to. */
    required property var table

    Row {
        Repeater {
            model: header.table.columns

            Item {
                id: title
                required property var modelData
                readonly property bool sorted: header.table.model.sortColumn === modelData.column

                width: header.table.widths[modelData.id]
                height: header.height

                Tip {
                    // What does not fit.
                    visible: hover.hovered && caption.truncated
                    text: title.modelData.title
                }
                Rectangle {
                    anchors.fill: parent
                    color: tap.pressed ? Look.pressed : hover.hovered ? Look.hover : "transparent"
                }
                Glyph {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: header.table.dense ? 0 : 3
                    implicitWidth: header.table.dense ? 9 : 12
                    implicitHeight: implicitWidth
                    visible: title.sorted
                    name: header.table.model.sortDescending ? "go-down-symbolic" : "go-up-symbolic"
                    opacity: 0.7
                }
                Label {
                    anchors { right: parent.right; rightMargin: 7; bottom: caption.top; bottomMargin: 1 }
                    visible: title.modelData.figures ?? false
                    font.pointSize: Look.font.pointSize * 1.16
                    text: header.table.model.totals[title.modelData.id] ?? ""
                }
                Label {
                    id: caption
                    x: header.table.dense ? 4 : title.modelData.id === "name" ? 16 : 7
                    width: parent.width - x - (header.table.dense ? 4 : 7)
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 4
                    horizontalAlignment: title.modelData.figures ? Text.AlignRight : Text.AlignLeft
                    small: true
                    dim: !header.table.dense
                    text: title.modelData.title
                }
                HoverHandler {
                    id: hover
                }
                TapHandler {
                    id: tap
                    onTapped: header.table.model.sortBy(title.modelData.column)
                }
                TapHandler {
                    acceptedButtons: Qt.RightButton
                    onTapped: header.table.headerMenuRequested(title.modelData.id)
                }
                Rectangle {
                    anchors.right: parent.right
                    width: 1
                    height: parent.height
                    color: Look.line
                }
                MouseArea {
                    property real start
                    anchors { right: parent.right; rightMargin: -4 }
                    z: 1
                    width: 8
                    height: parent.height
                    cursorShape: Qt.SplitHCursor
                    preventStealing: true
                    onPressed: mouse => start = title.width - mapToItem(header, mouse.x, 0).x
                    onPositionChanged: mouse => header.table.setWidth(title.modelData.id, Math.max(48, mapToItem(header, mouse.x, 0).x + start))
                    onReleased: Settings.setValue(`${header.table.settings}Width-${title.modelData.id}`, header.table.widths[title.modelData.id])
                }
            }
        }
    }
    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        visible: !header.table.dense
        color: Look.line
    }
}
