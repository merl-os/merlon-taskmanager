import QtQuick

/** The columns of a Table, to show them or hide them. */
Menu {
    id: menu

    required property Table table

    Repeater {
        model: menu.table.allColumns.filter(column => !column.fixed)
        MenuItem {
            required property var modelData
            text: modelData.title
            checkable: true
            checked: menu.table.shown.includes(modelData.id)
            onTriggered: menu.table.setShown(modelData.id, !menu.table.shown.includes(modelData.id))
        }
    }
}
