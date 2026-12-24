import QtQuick
import QtQuick.Templates as T

T.TextField {
    id: field

    implicitHeight: 33
    leftPadding: 42
    rightPadding: clear.visible ? 34 : 10
    verticalAlignment: TextInput.AlignVCenter
    font: Look.font
    color: Look.ink
    selectionColor: Look.accent
    selectedTextColor: Look.dark ? "black" : "white"
    selectByMouse: true
    inputMethodHints: Qt.ImhNoPredictiveText
    placeholderText: i18nc("@info:placeholder", "Type a name or a PID to search")
    Keys.onEscapePressed: event => {
        event.accepted = text.length > 0;
        clear.clicked();
    }

    background: Rectangle {
        radius: 4
        color: Look.dark ? Qt.alpha("white", field.activeFocus ? 0.03 : field.hovered ? 0.09 : 0.06)
                         : Qt.alpha("white", field.activeFocus ? 1 : field.hovered ? 0.6 : 0.8)
        border.width: 1
        border.color: Look.line

        // The line at the bottom, that takes the accent colour when typing.
        Rectangle {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: 1; rightMargin: 1 }
            height: field.activeFocus ? 2 : 1
            radius: 1
            color: field.activeFocus ? Look.accent : Qt.alpha(Look.ink, 0.25)
        }
    }

    Glyph {
        x: 13
        anchors.verticalCenter: parent.verticalCenter
        implicitWidth: 16
        implicitHeight: 16
        name: "search"
        opacity: 0.8
    }
    Label {
        anchors.fill: parent
        anchors.leftMargin: field.leftPadding
        anchors.rightMargin: field.rightPadding
        verticalAlignment: Text.AlignVCenter
        visible: field.text.length === 0 && field.preeditText.length === 0
        text: field.placeholderText
        dim: true
    }
    IconButton {
        id: clear
        anchors.right: parent.right
        anchors.rightMargin: 4
        anchors.verticalCenter: parent.verticalCenter
        implicitWidth: 26
        implicitHeight: 24
        glyphSize: 12
        visible: field.text.length > 0
        glyph: "dismiss"
        text: i18nc("@action:button", "Clear the search")
        onClicked: field.clear()
    }
}
