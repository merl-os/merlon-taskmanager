pragma ComponentBehavior: Bound

import QtQuick
import org.taskmanager.core

FocusScope {
    id: page

    required property RunDialog runDialog
    required property ConfirmDialog confirmDialog
    /** To another page, as in Main.open(). */
    signal opened(string where)

    readonly property var selection: Processes.selection
    readonly property bool canEnd: selection.canEnd ?? false
    readonly property bool canThrottle: selection.canThrottle ?? false

    // What the model keeps while it is open, for the next time.
    Component.onCompleted: {
        for (const name of ["groupedByType", "memoryAsPercent", "diskAsPercent", "networkAsPercent"]) {
            Processes[name] = Settings.value(name, Processes[name]);
        }
    }
    Connections {
        target: Processes
        function onGroupedByTypeChanged() {
            Settings.setValue("groupedByType", Processes.groupedByType);
        }
        function onUnitsChanged() {
            for (const name of ["memoryAsPercent", "diskAsPercent", "networkAsPercent"]) {
                Settings.setValue(name, Processes[name]);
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
        title: i18nc("@title page", "Processes")

        CommandButton {
            glyph: "run"
            compact: header.compact
            text: i18nc("@action:button", "Run new task")
            onClicked: page.runDialog.open()
        }
        CommandSeparator {}
        CommandButton {
            glyph: "end"
            compact: header.compact
            enabled: page.canEnd
            text: i18nc("@action:button", "End task")
            onClicked: commands.end(page.selection)
        }
        CommandButton {
            glyph: "efficiency"
            compact: header.compact
            enabled: page.canThrottle
            checked: page.selection.efficient ?? false
            text: i18nc("@action:button", "Efficiency mode")
            onClicked: commands.toggleEfficiency(page.selection)
        }
        IconButton {
            id: more
            glyph: "more"
            text: i18nc("@action:button", "See more")
            onClicked: viewMenu.popup(more, more.width - viewMenu.implicitWidth, more.height + 4)
        }
    }

    Table {
        id: table
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom }
        focus: true
        model: Processes
        initialColumns: ["name", "status", "cpu", "memory", "disk", "network", "gpu"]
        allColumns: [
            {id: "name", column: ProcessModel.Name, title: i18nc("@title:column", "Name"), width: 275, fixed: true},
            {id: "status", column: ProcessModel.Status, title: i18nc("@title:column", "Status"), width: 127},
            {id: "pid", column: ProcessModel.Pid, title: i18nc("@title:column", "PID"), width: 70},
            {id: "command", column: ProcessModel.Command, title: i18nc("@title:column", "Command line"), width: 260},
            {id: "cpu", column: ProcessModel.Cpu, title: i18nc("@title:column", "CPU"), width: 77, figures: true},
            {id: "memory", column: ProcessModel.Memory, title: i18nc("@title:column", "Memory"), width: 88, figures: true},
            {id: "disk", column: ProcessModel.Disk, title: i18nc("@title:column", "Disk"), width: 77, figures: true},
            {id: "network", column: ProcessModel.Network, title: i18nc("@title:column", "Network"), width: 77, figures: true},
            {id: "gpu", column: ProcessModel.Gpu, title: i18nc("@title:column", "GPU"), width: 77, figures: true},
            {id: "gpuEngine", column: ProcessModel.GpuEngine, title: i18nc("@title:column", "GPU engine"), width: 150},
            {id: "gpuMemory", column: ProcessModel.GpuMemory, title: i18nc("@title:column dedicated memory of the graphics card", "GPU memory"), width: 96, figures: true},
        ]
        onRowMenuRequested: rowMenu.popup()
        onHeaderMenuRequested: columnMenu.popup()
        onEndRequested: commands.end(page.selection)
    }

    Menu {
        id: viewMenu
        MenuItem {
            text: i18nc("@option:check", "Group by type")
            checkable: true
            checked: Processes.groupedByType
            onTriggered: Processes.groupedByType = !Processes.groupedByType
        }
        MenuItem {
            text: i18nc("@action:inmenu", "Expand all")
            onTriggered: Processes.expandAll()
        }
        MenuItem {
            text: i18nc("@action:inmenu", "Collapse all")
            onTriggered: Processes.collapseAll()
        }
        MenuSeparator {}
        ValuesMenu { model: Processes }
    }

    ColumnsMenu {
        id: columnMenu
        table: table
        MenuSeparator {}
        ValuesMenu { model: Processes }
    }

    Menu {
        id: rowMenu
        MenuItem {
            enabled: page.selection.expandable ?? false
            text: page.selection.expanded ? i18nc("@action:inmenu", "Collapse") : i18nc("@action:inmenu", "Expand")
            onTriggered: Processes.toggle(Processes.selectedKey)
        }
        MenuItem {
            enabled: page.selection.hasWindows ?? false
            text: i18nc("@action:inmenu a window", "Bring to front")
            onTriggered: Windows.activate(page.selection.pids)
        }
        MenuItem {
            enabled: page.canEnd
            text: i18nc("@action:inmenu", "End task")
            onTriggered: commands.end(page.selection)
        }
        MenuItem {
            enabled: page.canThrottle
            checkable: true
            checked: page.selection.efficient ?? false
            text: i18nc("@action:inmenu", "Efficiency mode")
            onTriggered: commands.toggleEfficiency(page.selection)
        }
        MenuSeparator {}
        ValuesMenu { model: Processes }
        MenuSeparator {}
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
