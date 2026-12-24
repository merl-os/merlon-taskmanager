import QtQuick
import QtQuick.Layouts

/** Title of the page and its commands. */
Item {
    id: header

    property string title
    default property alias commands: row.data

    /** Not enough room for the texts of the buttons. */
    readonly property bool compact: width < roomy
    /** The width that they need. */
    property int roomy: 620

    implicitHeight: 53

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.leftMargin: 17
        anchors.rightMargin: 8
        spacing: 4

        Label {
            Layout.fillWidth: true
            text: header.title
            font.weight: Font.DemiBold
        }
    }
    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Look.line
    }
}
