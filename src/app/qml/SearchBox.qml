import QtQuick
import QtQuick.Controls as QQC2

QQC2.TextField {
    id: field

    implicitHeight: 33
    leftPadding: 42
    rightPadding: clear.visible ? 34 : 10
    selectByMouse: true
    inputMethodHints: Qt.ImhNoPredictiveText
    placeholderText: i18nc("@info:placeholder", "Type a name or a PID to search")
    Keys.onEscapePressed: event => {
        event.accepted = text.length > 0;
        clear.clicked();
    }

    Glyph {
        x: 13
        anchors.verticalCenter: parent.verticalCenter
        name: "search"
        opacity: 0.8
    }
    IconButton {
        id: clear
        anchors.right: parent.right
        anchors.rightMargin: 4
        anchors.verticalCenter: parent.verticalCenter
        implicitWidth: 26
        implicitHeight: 24
        iconSize: 12
        visible: field.text.length > 0
        icon.name: "dialog-close"
        text: i18nc("@action:button", "Clear the search")
        onClicked: field.clear()
    }
}
