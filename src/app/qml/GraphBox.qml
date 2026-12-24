import QtQuick
import org.taskmanager.core

/** A graph with what it measures over it and its time under it. */
Item {
    id: box

    required property var history
    property color line
    property bool secondVisible: true
    property bool timeVisible: true

    Label {
        id: title
        anchors.left: parent.left
        anchors.right: ceiling.left
        small: true
        dim: true
        text: box.history?.label ?? ""
    }
    Label {
        id: ceiling
        anchors.right: parent.right
        small: true
        dim: true
        text: box.history?.ceiling ?? ""
    }
    Graph {
        anchors { left: parent.left; right: parent.right; top: title.bottom; topMargin: 3; bottom: box.timeVisible ? time.top : parent.bottom; bottomMargin: box.timeVisible ? 3 : 0 }
        history: box.history
        line: box.line
        grid: Qt.alpha(Look.ink, 0.07)
        frame: Qt.alpha(Look.ink, 0.42)
        detailed: true
        secondVisible: box.secondVisible
    }
    Label {
        id: time
        anchors { left: parent.left; bottom: parent.bottom }
        visible: box.timeVisible
        small: true
        dim: true
        text: Pace.span
    }
    Label {
        anchors { right: parent.right; bottom: parent.bottom }
        visible: box.timeVisible
        small: true
        dim: true
        text: "0"
    }
}
