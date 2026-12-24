import QtQuick
import QtQuick.Layouts

Dialog {
    id: dialog

    property string message
    property var action

    /** @param action what to do if the answer is yes */
    function ask(title: string, message: string, acceptText: string, action: var) {
        dialog.title = title;
        dialog.message = message;
        dialog.acceptText = acceptText;
        dialog.action = action;
        open();
    }

    onAccepted: action()

    Label {
        Layout.fillWidth: true
        text: dialog.message
        wrapMode: Text.Wrap
        elide: Text.ElideNone
    }
}
