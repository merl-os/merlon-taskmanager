pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as QQC2
import org.taskmanager.core

/** Who has a session open, and what each one is using. */
FocusScope {
    id: page

    required property RunDialog runDialog
    required property ConfirmDialog confirmDialog
    signal opened(string where)

    readonly property var selection: Users.selection
    readonly property bool isUser: selection.kind === ProcessModel.UserRow
    readonly property bool canEnd: selection.canEnd ?? false

    function disconnect() {
        const chosen = selection;
        confirmDialog.ask(i18nc("@title:window", "Do you want to disconnect “%1”?", chosen.name),
                          i18nc("@info", "The screen is locked and the programs stay open. To go on, the password has to be typed again."),
                          i18nc("@action:button leave the session open and lock it", "Disconnect"),
                          () => Actions.disconnectSession(chosen.session));
    }
    function signOut() {
        const chosen = selection;
        const own = chosen.own;
        if (own) {
            Actions.signOut(chosen.session, true); // Plasma asks
            return;
        }
        confirmDialog.ask(i18nc("@title:window", "Do you want to sign out “%1”?", chosen.name),
                          i18nc("@info", "All the programs of this user are closed, and what they have not saved is lost."),
                          i18nc("@action:button end the session", "Sign out"),
                          () => Actions.signOut(chosen.session, false));
    }

    Component.onCompleted: {
        for (const name of ["memoryAsPercent", "diskAsPercent", "networkAsPercent"]) {
            Users[name] = Settings.value(`Users-${name}`, false);
        }
    }
    Connections {
        target: Users
        function onUnitsChanged() {
            for (const name of ["memoryAsPercent", "diskAsPercent", "networkAsPercent"]) {
                Settings.setValue(`Users-${name}`, Users[name]);
            }
        }
    }
    TaskCommands {
        id: commands
        dialog: page.confirmDialog
    }

    PageHeader {
        id: header
        width: parent.width
        title: i18nc("@title page", "Users")

        CommandButton {
            icon.name: "system-run"
            compact: header.compact
            text: i18nc("@action:button", "Run new task")
            onClicked: page.runDialog.open()
        }
        CommandSeparator {}
        CommandButton {
            icon.name: page.isUser || !page.canEnd ? "im-kick-user" : "process-stop"
            compact: header.compact
            enabled: page.isUser ? page.selection.canDisconnect : page.canEnd
            text: page.isUser || !page.canEnd ? i18nc("@action:button leave the session open and lock it", "Disconnect") : i18nc("@action:button", "End task")
            onClicked: page.isUser ? page.disconnect() : commands.end(page.selection)
        }
        CommandButton {
            icon.name: "system-users"
            compact: header.compact
            text: i18nc("@action:button", "Manage user accounts")
            onClicked: Actions.openSettings("kcm_users")
        }
        CommandSeparator {}
        IconButton {
            id: more
            icon.name: "overflow-menu"
            text: i18nc("@action:button", "See more")
            onClicked: viewMenu.popup(more, more.width - viewMenu.implicitWidth, more.height + 4)
        }
    }

    Table {
        id: table
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom }
        focus: true
        model: Users
        settings: "Users-"
        initialColumns: ["name", "status", "cpu", "memory", "disk", "network", "gpu"]
        allColumns: [
            {id: "name", column: ProcessModel.Name, title: i18nc("@title:column", "User"), width: 227, fixed: true},
            {id: "status", column: ProcessModel.Status, title: i18nc("@title:column", "Status"), width: 127},
            {id: "cpu", column: ProcessModel.Cpu, title: i18nc("@title:column", "CPU"), width: 77, figures: true},
            {id: "memory", column: ProcessModel.Memory, title: i18nc("@title:column", "Memory"), width: 88, figures: true},
            {id: "disk", column: ProcessModel.Disk, title: i18nc("@title:column", "Disk"), width: 77, figures: true},
            {id: "network", column: ProcessModel.Network, title: i18nc("@title:column", "Network"), width: 77, figures: true},
            {id: "gpu", column: ProcessModel.Gpu, title: i18nc("@title:column", "GPU"), width: 77, figures: true},
            {id: "gpuEngine", column: ProcessModel.GpuEngine, title: i18nc("@title:column", "GPU engine"), width: 150},
            {id: "gpuMemory", column: ProcessModel.GpuMemory, title: i18nc("@title:column dedicated memory of the graphics card", "GPU memory"), width: 96, figures: true},
        ]
        onRowMenuRequested: page.isUser ? userMenu.popup() : rowMenu.popup()
        onHeaderMenuRequested: columnMenu.popup()
        onEndRequested: commands.end(page.selection)
    }

    Menu {
        id: viewMenu
        MenuItem {
            text: i18nc("@action:inmenu", "Expand all")
            onTriggered: Users.expandAll()
        }
        MenuItem {
            text: i18nc("@action:inmenu", "Collapse all")
            onTriggered: Users.collapseAll()
        }
        QQC2.MenuSeparator {}
        ValuesMenu { model: Users }
    }
    ColumnsMenu {
        id: columnMenu
        table: table
        QQC2.MenuSeparator {}
        ValuesMenu { model: Users }
    }
    Menu {
        id: userMenu
        MenuItem {
            enabled: page.selection.expandable ?? false
            text: page.selection.expanded ? i18nc("@action:inmenu", "Collapse") : i18nc("@action:inmenu", "Expand")
            onTriggered: Users.toggle(Users.selectedKey)
        }
        MenuItem {
            enabled: page.selection.canDisconnect ?? false
            text: i18nc("@action:inmenu leave the session open and lock it", "Disconnect")
            onTriggered: page.disconnect()
        }
        MenuItem {
            text: i18nc("@action:inmenu end the session", "Sign out")
            onTriggered: page.signOut()
        }
        QQC2.MenuSeparator {}
        MenuItem {
            text: i18nc("@action:inmenu", "Manage user accounts")
            onTriggered: Actions.openSettings("kcm_users")
        }
    }
    Menu {
        id: rowMenu
        MenuItem {
            enabled: page.canEnd
            text: i18nc("@action:inmenu", "End task")
            onTriggered: commands.end(page.selection)
        }
        SignalsMenu {
            selection: page.selection
            commands: commands
        }
        QQC2.MenuSeparator {}
        ValuesMenu { model: Users }
        QQC2.MenuSeparator {}
        MenuItem {
            enabled: (page.selection.pid ?? 0) > 0
            text: i18nc("@action:inmenu", "Go to details")
            onTriggered: page.opened(`details/${page.selection.pid}`)
        }
        MenuItem {
            enabled: (page.selection.executable ?? "").length > 0
            text: i18nc("@action:inmenu", "Open file location")
            onTriggered: Actions.showInFolder(page.selection.executable)
        }
        MenuItem {
            text: i18nc("@action:inmenu", "Search online")
            onTriggered: Actions.searchOnline(page.selection.name)
        }
        MenuItem {
            enabled: (page.selection.executable ?? "").length > 0
            text: i18nc("@action:inmenu", "Properties")
            onTriggered: Actions.showProperties(page.selection.executable)
        }
    }
}
