pragma ComponentBehavior: Bound

import QtQuick

/** A list of boxes to tick, in a frame. */
Rectangle {
    id: frame

    /** Of each one: text, checked and enabled. */
    required property var entries
    signal toggled(int index)

    implicitHeight: 200
    radius: 4
    color: Look.dark ? Qt.alpha("black", 0.2) : "white"
    border.width: 1
    border.color: Look.line

    ListView {
        id: list
        anchors.fill: parent
        anchors.margins: 8
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        // By their number, so that ticking one does not make them all again.
        model: frame.entries.length
        delegate: CheckBox {
            required property int index
            readonly property var entry: frame.entries[index]
            width: list.width - 12
            implicitHeight: 28
            text: entry?.text ?? ""
            checked: entry?.checked ?? false
            enabled: entry?.enabled ?? true
            // Whether it is ticked or not is for whoever uses the list to say.
            nextCheckState: () => checkState
            onClicked: frame.toggled(index)
        }
    }
    ThinScrollBar {
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
        position: list.contentHeight > 0 ? list.contentY / list.contentHeight : 0
        size: list.contentHeight > 0 ? list.height / list.contentHeight : 1
        onMoved: position => list.contentY = position * list.contentHeight
    }
}
