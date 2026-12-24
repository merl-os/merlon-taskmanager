import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Templates as T
import org.taskmanager.core

/** "Run new task". */
Dialog {
    id: dialog

    title: i18nc("@title:window", "Create new task")
    acceptText: i18nc("@action:button run a program", "OK")
    canAccept: command.text.trim().length > 0
    onOpened: {
        command.forceActiveFocus();
        command.selectAll();
    }
    onAccepted: Actions.run(command.text, administrator.checked)

    Label {
        Layout.fillWidth: true
        text: i18nc("@info", "Type the name of a program, folder, document or Internet resource, and it will be opened for you.")
        wrapMode: Text.Wrap
        elide: Text.ElideNone
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 8

        T.TextField {
            id: command
            Layout.fillWidth: true
            implicitHeight: 32
            leftPadding: 10
            rightPadding: 10
            verticalAlignment: TextInput.AlignVCenter
            font: Look.font
            color: Look.ink
            selectionColor: Look.accent
            selectedTextColor: Look.dark ? "black" : "white"
            selectByMouse: true
            inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
            onAccepted: dialog.accept()
            background: Rectangle {
                radius: 4
                color: Look.dark ? Qt.alpha("black", 0.2) : "white"
                border.width: 1
                border.color: Look.line
                Rectangle {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                    height: command.activeFocus ? 2 : 1
                    radius: 1
                    color: command.activeFocus ? Look.accent : Qt.alpha(Look.ink, 0.4)
                }
            }
        }
        PushButton {
            text: i18nc("@action:button choose a file", "Browse…")
            onClicked: files.open()
        }
    }
    CheckBox {
        id: administrator
        Layout.fillWidth: true
        text: i18nc("@option:check", "Create this task with administrative privileges")
    }

    FileDialog {
        id: files
        onAccepted: {
            const path = decodeURIComponent(selectedFile.toString().replace(/^file:\/\//, ""));
            command.text = /[^\w@%+=:,.\/-]/.test(path) ? `'${path.replace(/'/g, "'\\''")}'` : path;
            command.forceActiveFocus();
        }
    }
}
