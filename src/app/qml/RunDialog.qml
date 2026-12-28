import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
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

        QQC2.TextField {
            id: command
            Layout.fillWidth: true
            inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
            onAccepted: if (dialog.canAccept) dialog.accept()
        }
        QQC2.Button {
            Layout.minimumWidth: 96
            text: i18nc("@action:button choose a file", "Browse…")
            onClicked: files.open()
        }
    }
    QQC2.CheckBox {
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
