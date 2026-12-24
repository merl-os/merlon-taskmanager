import QtQuick

/** One of the options inside a SettingCard. */
Item {
    id: row

    property bool ruled: true
    default property alias control: place.data

    width: parent?.width ?? 0
    implicitHeight: 50

    Rectangle {
        width: parent.width
        height: 1
        visible: row.ruled
        color: Look.line
    }
    Item {
        id: place
        anchors { fill: parent; leftMargin: 67; rightMargin: 16 }
    }
}
