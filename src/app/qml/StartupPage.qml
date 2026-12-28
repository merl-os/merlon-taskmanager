pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Window
import org.taskmanager.core

/** What opens by itself when the session starts. */
FocusScope {
    id: page

    readonly property var selection: Startup.selection
    readonly property bool chosen: selection.key !== undefined
    readonly property bool enabledNow: selection.enabled ?? false

    PageHeader {
        id: header
        width: parent.width
        title: i18nc("@title page", "Startup apps")
        roomy: 740

        CommandButton {
            icon.name: "list-add"
            compact: header.compact
            text: i18nc("@action:button to those that open by themselves", "Add an app")
            onClicked: AppChooser.open(page.Window.window)
        }
        CommandSeparator {}
        CommandButton {
            icon.name: "dialog-ok"
            compact: header.compact
            enabled: page.chosen && !page.enabledNow
            text: i18nc("@action:button that an application opens by itself", "Enable")
            onClicked: Startup.setEnabled(page.selection.key, true)
        }
        CommandButton {
            icon.name: "process-stop"
            compact: header.compact
            enabled: page.chosen && page.enabledNow
            text: i18nc("@action:button that an application opens by itself", "Disable")
            onClicked: Startup.setEnabled(page.selection.key, false)
        }
        CommandButton {
            icon.name: "document-properties"
            compact: header.compact
            enabled: page.chosen
            text: i18nc("@action:button", "Properties")
            onClicked: Actions.showProperties(page.selection.file)
        }
    }

    Item {
        id: bios
        anchors { left: parent.left; right: parent.right; top: header.bottom }
        height: 51
        Label {
            anchors { right: parent.right; rightMargin: 19; verticalCenter: parent.verticalCenter }
            visible: Startup.biosTime > 0
            small: true
            text: i18nc("@info", "Last BIOS time: %1 seconds", Startup.biosTime.toLocaleString(Qt.locale(), "f", 1))
        }
    }
    Table {
        id: table
        anchors { left: parent.left; right: parent.right; top: bios.bottom; bottom: parent.bottom }
        focus: true
        model: Startup
        settings: "Startup-"
        headerHeight: 36
        initialColumns: ["name", "publisher", "status", "impact", "time"]
        allColumns: [
            {id: "name", column: StartupModel.Name, title: i18nc("@title:column", "Name"), width: 260, fixed: true},
            {id: "publisher", column: StartupModel.Publisher, title: i18nc("@title:column who made an application", "Publisher"), width: 158},
            {id: "status", column: StartupModel.Status, title: i18nc("@title:column", "Status"), width: 106},
            {id: "impact", column: StartupModel.Impact, title: i18nc("@title:column", "Startup impact"), width: 120},
            {id: "time", column: StartupModel.Time, title: i18nc("@title:column how long an application takes to open", "Startup time"), width: 120, figures: true},
            {id: "type", column: StartupModel.Type, title: i18nc("@title:column for whom an application opens by itself", "Startup type"), width: 120},
            {id: "cpu", column: StartupModel.Cpu, title: i18nc("@title:column processor time that an application takes to open", "CPU at startup"), width: 110, figures: true},
            {id: "disk", column: StartupModel.Disk, title: i18nc("@title:column what an application reads and writes to open", "Disk I/O at startup"), width: 130, figures: true},
            {id: "running", column: StartupModel.Running, title: i18nc("@title:column whether an application is open", "Running now"), width: 130},
            {id: "command", column: StartupModel.Command, title: i18nc("@title:column", "Command line"), width: 300},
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
            text: page.enabledNow ? i18nc("@action:inmenu that an application opens by itself", "Disable")
                                  : i18nc("@action:inmenu that an application opens by itself", "Enable")
            onTriggered: Startup.setEnabled(page.selection.key, !page.enabledNow)
        }
        MenuItem {
            enabled: page.selection.removable ?? false
            text: i18nc("@action:inmenu so that it does not open by itself any more", "Remove from startup")
            onTriggered: Startup.remove(page.selection.key)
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
            text: i18nc("@action:inmenu", "Properties")
            onTriggered: Actions.showProperties(page.selection.file)
        }
    }
}
