pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as QQC2
import org.taskmanager.core

/** Every process, one by one. */
FocusScope {
    id: page

    required property RunDialog runDialog
    required property ConfirmDialog confirmDialog
    signal opened(string where)

    readonly property var selection: Details.selection
    readonly property bool canEnd: selection.canEnd ?? false

    /** @param part the pid of a process */
    function open(part: string) {
        Details.selectProcess(parseInt(part));
        Qt.callLater(table.reveal);
    }
    function end(tree: bool) {
        const chosen = selection;
        if (!chosen.canEnd) {
            return;
        }
        if (tree) {
            confirmDialog.ask(i18nc("@title:window", "Do you want to end the process tree of “%1”?", chosen.name),
                              i18nc("@info number of processes", "It and all that it has started will end: %1 in total. What they have not saved will be lost and, if they are part of the system, it may become unstable.", chosen.tree.length),
                              i18nc("@action:button", "End process tree"), () => Actions.end(chosen.tree));
        } else {
            confirmDialog.ask(i18nc("@title:window", "Do you want to end “%1”?", chosen.name),
                              i18nc("@info", "If an open program is using it, it will close and what you have not saved will be lost. If it is part of the system, it may become unstable."),
                              i18nc("@action:button", "End process"), () => Actions.end(chosen.processes));
        }
    }
    function setPriority(priority: int) {
        const chosen = selection;
        if (priority === chosen.priority) {
            return;
        }
        confirmDialog.ask(i18nc("@title:window", "Do you want to change the priority of “%1”?", chosen.name),
                          i18nc("@info", "Changing the priority of some processes may make the system unstable. To raise it, the password is needed.\n\nIt only counts against the other processes of the same app. To put a whole app before or after the others, set its priority in Processes."),
                          i18nc("@action:button", "Change priority"), () => Actions.setPriority(chosen.processes[0], priority));
    }

    TaskCommands {
        id: commands
        dialog: page.confirmDialog
    }

    PageHeader {
        id: header
        width: parent.width
        title: i18nc("@title page", "Details")

        CommandButton {
            icon.name: "system-run"
            compact: header.compact
            text: i18nc("@action:button", "Run new task")
            onClicked: page.runDialog.open()
        }
        CommandSeparator {}
        CommandButton {
            icon.name: "process-stop"
            compact: header.compact
            enabled: page.canEnd
            text: i18nc("@action:button", "End task")
            onClicked: page.end(false)
        }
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
        model: Details
        settings: "Details-"
        dense: true
        rowHeight: 19
        headerHeight: 24
        initialColumns: ["name", "pid", "status", "user", "cpu", "memory", "architecture", "description"]
        allColumns: [
            {id: "name", column: DetailsModel.Name, title: i18nc("@title:column", "Name"), width: 160, fixed: true},
            {id: "pid", column: DetailsModel.Pid, title: i18nc("@title:column", "PID"), width: 53},
            {id: "status", column: DetailsModel.Status, title: i18nc("@title:column", "Status"), width: 84},
            {id: "user", column: DetailsModel.User, title: i18nc("@title:column", "User name"), width: 85},
            {id: "session", column: DetailsModel.Session, title: i18nc("@title:column", "Session ID"), width: 72, figures: true},
            {id: "cpu", column: DetailsModel.Cpu, title: i18nc("@title:column", "CPU"), width: 42, figures: true},
            {id: "cpuTime", column: DetailsModel.CpuTime, title: i18nc("@title:column", "CPU time"), width: 84, figures: true},
            {id: "workingSet", column: DetailsModel.WorkingSet, title: i18nc("@title:column", "Working set (memory)"), width: 85, figures: true},
            {id: "memory", column: DetailsModel.Memory, title: i18nc("@title:column", "Memory (private working set)"), width: 85, figures: true},
            {id: "sharedMemory", column: DetailsModel.SharedMemory, title: i18nc("@title:column", "Memory (shared working set)"), width: 85, figures: true},
            {id: "commitSize", column: DetailsModel.CommitSize, title: i18nc("@title:column", "Commit size"), width: 85, figures: true},
            {id: "pageFaults", column: DetailsModel.PageFaults, title: i18nc("@title:column", "Page faults"), width: 85, figures: true},
            {id: "newPageFaults", column: DetailsModel.NewPageFaults, title: i18nc("@title:column", "PF delta"), width: 70, figures: true},
            {id: "basePriority", column: DetailsModel.BasePriority, title: i18nc("@title:column", "Base priority"), width: 120},
            {id: "handles", column: DetailsModel.Handles, title: i18nc("@title:column", "Handles"), width: 85, figures: true},
            {id: "threads", column: DetailsModel.Threads, title: i18nc("@title:column", "Threads"), width: 75, figures: true},
            {id: "reads", column: DetailsModel.Reads, title: i18nc("@title:column", "I/O reads"), width: 85, figures: true},
            {id: "writes", column: DetailsModel.Writes, title: i18nc("@title:column", "I/O writes"), width: 85, figures: true},
            {id: "readBytes", column: DetailsModel.ReadBytes, title: i18nc("@title:column", "I/O read bytes"), width: 110, figures: true},
            {id: "writtenBytes", column: DetailsModel.WrittenBytes, title: i18nc("@title:column", "I/O write bytes"), width: 110, figures: true},
            {id: "path", column: DetailsModel.Path, title: i18nc("@title:column", "Image path name"), width: 260},
            {id: "command", column: DetailsModel.Command, title: i18nc("@title:column", "Command line"), width: 300},
            {id: "architecture", column: DetailsModel.Architecture, title: i18nc("@title:column", "Architecture"), width: 72},
            {id: "elevated", column: DetailsModel.Elevated, title: i18nc("@title:column", "Elevated"), width: 72},
            {id: "gpu", column: DetailsModel.Gpu, title: i18nc("@title:column", "GPU"), width: 42, figures: true},
            {id: "gpuEngine", column: DetailsModel.GpuEngine, title: i18nc("@title:column", "GPU engine"), width: 120},
            {id: "gpuMemory", column: DetailsModel.GpuMemory, title: i18nc("@title:column", "Dedicated GPU memory"), width: 95, figures: true},
            {id: "description", column: DetailsModel.Description, title: i18nc("@title:column", "Description"), width: 320},
        ]
        onRowMenuRequested: rowMenu.popup()
        onHeaderMenuRequested: id => {
            headerMenu.column = id;
            headerMenu.popup();
        }
        onEndRequested: page.end(false)
    }

    ColumnsDialog {
        id: columnsDialog
        table: table
    }
    AffinityDialog {
        id: affinityDialog
    }

    Menu {
        id: viewMenu
        MenuItem {
            text: i18nc("@action:inmenu", "Select columns")
            onTriggered: columnsDialog.open()
        }
    }
    Menu {
        id: headerMenu
        property string column
        MenuItem {
            enabled: headerMenu.column !== "name"
            text: i18nc("@action:inmenu", "Hide column")
            onTriggered: table.setShown(headerMenu.column, false)
        }
        MenuItem {
            text: i18nc("@action:inmenu", "Select columns")
            onTriggered: columnsDialog.open()
        }
    }

    component PriorityItem: MenuItem {
        required property int priority
        text: Details.priorityName(priority)
        checkable: true
        autoExclusive: true
        checked: page.selection.priority === priority
        enabled: page.selection.canPrioritize ?? false
        onTriggered: page.setPriority(priority)
    }
    Menu {
        id: rowMenu
        MenuItem {
            enabled: page.canEnd
            text: i18nc("@action:inmenu", "End task")
            onTriggered: page.end(false)
        }
        MenuItem {
            enabled: page.canEnd
            text: i18nc("@action:inmenu", "End process tree")
            onTriggered: page.end(true)
        }
        SignalsMenu {
            selection: page.selection
            commands: commands
        }
        QQC2.MenuSeparator {}
        Menu {
            title: i18nc("@title:menu", "Set priority")
            PriorityItem { priority: DetailsModel.RealTime }
            PriorityItem { priority: DetailsModel.High }
            PriorityItem { priority: DetailsModel.AboveNormal }
            PriorityItem { priority: DetailsModel.Normal }
            PriorityItem { priority: DetailsModel.BelowNormal }
            PriorityItem { priority: DetailsModel.Low }
        }
        MenuItem {
            enabled: page.canEnd
            text: i18nc("@action:inmenu", "Set affinity")
            onTriggered: affinityDialog.ask(page.selection.name, page.selection.processes[0])
        }
        QQC2.MenuSeparator {}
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
        MenuItem {
            enabled: (page.selection.service ?? "").length > 0
            text: i18nc("@action:inmenu", "Go to service")
            onTriggered: page.opened(`services/${page.selection.service}`)
        }
    }
}
