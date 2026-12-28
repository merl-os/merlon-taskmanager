pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as QQC2

/** One of a few, in a list that opens over the button. */
QQC2.ComboBox {
    id: box

    /** The value of the one that is chosen. The model is a list of maps with value and text. */
    property string chosen
    signal picked(string value)

    readonly property int entryHeight: 34

    textRole: "text"
    valueRole: "value"
    currentIndex: model.findIndex(entry => entry.value === chosen)
    onActivated: index => {
        picked(model[index].value);
        // Choosing breaks it.
        currentIndex = Qt.binding(() => model.findIndex(entry => entry.value === chosen));
    }

    implicitWidth: 134
    focusPolicy: Qt.StrongFocus
    wheelEnabled: false // the page is what moves

    delegate: QQC2.ItemDelegate {
        id: entry
        required property var modelData
        required property int index
        width: ListView.view?.width ?? 0
        height: box.entryHeight
        text: modelData.text
        highlighted: box.highlightedIndex === index

        Rectangle {
            anchors { left: parent.left; leftMargin: entry.leftInset; verticalCenter: parent.verticalCenter }
            width: 3
            height: 16
            radius: 1.5
            visible: box.currentIndex === entry.index
            color: Look.accent
        }
    }
    // As in Windows, the chosen one stays where it was.
    popup.y: -Math.max(0, currentIndex) * entryHeight - popup.topPadding
    popup.margins: 6
    popup.enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 90 }
    }
}
