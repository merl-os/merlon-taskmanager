import QtQuick

/** Says that something went wrong, for a while. */
Rectangle {
    id: notice

    function show(message: string) {
        label.text = message;
        opacity = 1;
        timer.restart();
    }

    width: Math.min(parent.width - 48, label.implicitWidth + 52)
    height: label.height + 24
    radius: 8
    visible: opacity > 0
    opacity: 0
    color: Look.raised
    border.width: 1
    border.color: Look.negative

    Behavior on opacity {
        NumberAnimation { duration: 150 }
    }
    Timer {
        id: timer
        interval: 7000
        onTriggered: notice.opacity = 0
    }
    Label {
        id: label
        x: 16
        y: 12
        width: parent.width - 52
        wrapMode: Text.Wrap
        elide: Text.ElideNone
    }
    IconButton {
        anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
        implicitWidth: 26
        implicitHeight: 24
        iconSize: 12
        icon.name: "dialog-close"
        text: i18nc("@action:button", "Close")
        onClicked: notice.opacity = 0
    }
}
