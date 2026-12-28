pragma ComponentBehavior: Bound

import QtQuick
import org.taskmanager.core

/** What each application has taken in the last month. */
FocusScope {
    id: page

    required property RunDialog runDialog
    required property ConfirmDialog confirmDialog

    function clear() {
        confirmDialog.ask(i18nc("@title:window", "Delete usage history?"),
                          i18nc("@info", "It will be counted again from now on. What the system keeps in its journal is not deleted."),
                          i18nc("@action:button", "Delete"), () => AppHistory.clear());
    }

    PageHeader {
        id: header
        width: parent.width
        title: i18nc("@title page", "App history")

        CommandButton {
            icon.name: "system-run"
            compact: header.compact
            text: i18nc("@action:button", "Run new task")
            onClicked: page.runDialog.open()
        }
        CommandSeparator {}
        IconButton {
            id: more
            icon.name: "overflow-menu"
            text: i18nc("@action:button", "See more")
            onClicked: moreMenu.popup(more, more.width - moreMenu.implicitWidth, more.height + 4)
        }
    }

    Column {
        id: about
        anchors { left: parent.left; right: parent.right; top: header.bottom; leftMargin: 16; rightMargin: 16 }
        topPadding: 14
        bottomPadding: 8
        spacing: 2
        Label {
            width: parent.width
            small: true
            wrapMode: Text.Wrap
            elide: Text.ElideNone
            text: (AppHistory.allProcesses ? i18nc("@info %1 is a date", "Resource usage since %1 for current user and system accounts.", AppHistory.since)
                                           : i18nc("@info %1 is a date", "Resource usage since %1 for current user account.", AppHistory.since))
                  + " " + i18nc("@info", "The network is only counted while Task Manager is open.")
        }
        LinkButton {
            text: i18nc("@action:button", "Delete usage history")
            onClicked: page.clear()
        }
    }
    Table {
        id: table
        anchors { left: parent.left; right: parent.right; top: about.bottom; bottom: parent.bottom }
        focus: true
        model: AppHistory
        settings: "History-"
        headerHeight: 36
        initialColumns: ["name", "cpuTime", "network"]
        allColumns: [
            {id: "name", column: HistoryModel.Name, title: i18nc("@title:column", "Name"), width: 260, fixed: true},
            {id: "cpuTime", column: HistoryModel.CpuTime, title: i18nc("@title:column", "CPU time"), width: 113, figures: true},
            {id: "network", column: HistoryModel.Network, title: i18nc("@title:column", "Network"), width: 113, figures: true},
        ]
        onRowMenuRequested: rowMenu.popup()
        onHeaderMenuRequested: columnMenu.popup()
    }

    ColumnsMenu {
        id: columnMenu
        table: table
    }
    Menu {
        id: moreMenu
        MenuItem {
            checkable: true
            checked: Options.allHistory
            text: i18nc("@option:check", "Show history for all processes")
            onTriggered: Options.set("allHistory", !Options.allHistory)
        }
        MenuItem {
            text: i18nc("@action:button", "Delete usage history")
            onTriggered: page.clear()
        }
    }
    Menu {
        id: rowMenu
        MenuItem {
            text: i18nc("@action:inmenu", "Search online")
            onTriggered: Actions.searchOnline(AppHistory.selection.name)
        }
    }
}
