import QtQuick
import QtQuick.Layouts

/** "Select columns", for the tables with too many for a menu. */
Dialog {
    id: dialog

    required property Table table
    property var chosen: []

    title: i18nc("@title:window", "Select columns")
    acceptText: i18nc("@action:button", "OK")
    onAboutToShow: chosen = table.shown
    onAccepted: {
        for (const column of table.allColumns) {
            if (!column.fixed && table.shown.includes(column.id) !== chosen.includes(column.id)) {
                table.setShown(column.id, chosen.includes(column.id));
            }
        }
    }

    Label {
        Layout.fillWidth: true
        text: i18nc("@info", "Select the columns that will appear in the table.")
        wrapMode: Text.Wrap
        elide: Text.ElideNone
    }
    CheckList {
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(320, (dialog.parent?.height ?? 600) - 260)
        entries: dialog.table.allColumns.map(column => ({text: column.title, checked: column.fixed || dialog.chosen.includes(column.id), enabled: !column.fixed}))
        onToggled: index => {
            const id = dialog.table.allColumns[index].id;
            dialog.chosen = dialog.chosen.includes(id) ? dialog.chosen.filter(other => other !== id) : dialog.chosen.concat([id]);
        }
    }
}
