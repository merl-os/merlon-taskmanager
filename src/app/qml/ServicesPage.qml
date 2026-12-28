pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as QQC2
import org.taskmanager.core

/** What systemd keeps running, for the computer and for the user. */
FocusScope {
    id: page

    required property RunDialog runDialog
    required property ConfirmDialog confirmDialog
    signal opened(string where)

    readonly property var selection: Services.selection
    readonly property bool canStart: selection.canStart ?? false
    readonly property bool canStop: selection.canStop ?? false

    /** @param part such as "system:sshd.service" */
    function open(part: string) {
        Services.select(part);
        Qt.callLater(table.reveal);
    }
    function stop(again: bool) {
        const chosen = selection;
        const act = () => again ? ServiceManager.restart(chosen.key) : ServiceManager.stop(chosen.key);
        if (!chosen.critical) {
            act();
            return;
        }
        confirmDialog.ask(again ? i18nc("@title:window a service", "Do you want to restart “%1”?", chosen.name)
                                : i18nc("@title:window a service", "Do you want to stop “%1”?", chosen.name),
                          i18nc("@info", "The session depends on it. It may close, and what you have not saved would be lost."),
                          again ? i18nc("@action:button a service", "Restart") : i18nc("@action:button a service", "Stop"), act);
    }

    Binding {
        target: ServiceManager
        property: "watching"
        value: page.visible
    }

    PageHeader {
        id: header
        width: parent.width
        title: i18nc("@title page", "Services")
        roomy: 740

        CommandButton {
            icon.name: "system-run"
            compact: header.compact
            text: i18nc("@action:button", "Run new task")
            onClicked: page.runDialog.open()
        }
        CommandSeparator {}
        CommandButton {
            icon.name: "media-playback-start"
            compact: header.compact
            enabled: page.canStart
            text: i18nc("@action:button a service", "Start")
            onClicked: ServiceManager.start(page.selection.key)
        }
        CommandButton {
            icon.name: "media-playback-stop"
            compact: header.compact
            enabled: page.canStop
            text: i18nc("@action:button a service", "Stop")
            onClicked: page.stop(false)
        }
        CommandButton {
            icon.name: "system-reboot"
            compact: header.compact
            enabled: page.canStop
            text: i18nc("@action:button a service", "Restart")
            onClicked: page.stop(true)
        }
    }

    Table {
        id: table
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom }
        focus: true
        model: Services
        settings: "Services-"
        dense: true
        rowHeight: 22
        headerHeight: 24
        initialColumns: ["name", "pid", "description", "status", "group"]
        allColumns: [
            {id: "name", column: ServicesModel.Name, title: i18nc("@title:column", "Name"), width: 230, fixed: true},
            {id: "pid", column: ServicesModel.Pid, title: i18nc("@title:column", "PID"), width: 53},
            {id: "description", column: ServicesModel.Description, title: i18nc("@title:column", "Description"), width: 390},
            {id: "status", column: ServicesModel.Status, title: i18nc("@title:column", "Status"), width: 100},
            {id: "group", column: ServicesModel.Group, title: i18nc("@title:column", "Group"), width: 130},
        ]
        onRowMenuRequested: rowMenu.popup()
        onHeaderMenuRequested: columnMenu.popup()
    }

    ColumnsMenu {
        id: columnMenu
        table: table
    }
    Menu {
        id: rowMenu
        MenuItem {
            enabled: page.canStart
            text: i18nc("@action:inmenu a service", "Start")
            onTriggered: ServiceManager.start(page.selection.key)
        }
        MenuItem {
            enabled: page.canStop
            text: i18nc("@action:inmenu a service", "Stop")
            onTriggered: page.stop(false)
        }
        MenuItem {
            enabled: page.canStop
            text: i18nc("@action:inmenu a service", "Restart")
            onTriggered: page.stop(true)
        }
        QQC2.MenuSeparator {}
        MenuItem {
            enabled: (page.selection.file ?? "").length > 0
            text: i18nc("@action:inmenu", "Open file location")
            onTriggered: Actions.showInFolder(page.selection.file)
        }
        MenuItem {
            text: i18nc("@action:inmenu", "Search online")
            onTriggered: Actions.searchOnline(page.selection.name)
        }
        MenuItem {
            enabled: (page.selection.pid ?? 0) > 0
            text: i18nc("@action:inmenu", "Go to details")
            onTriggered: page.opened(`details/${page.selection.pid}`)
        }
    }
}
