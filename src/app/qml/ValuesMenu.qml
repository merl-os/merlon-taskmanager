import QtQuick
import org.taskmanager.core

/** Whether each resource is shown as a percentage or as what it is. */
Menu {
    id: values

    /** A ProcessModel. */
    required property var model

    title: i18nc("@title:menu", "Resource values")

    component UnitsMenu: Menu {
        id: units
        required property string property
        title: property === "memoryAsPercent" ? i18nc("@title:menu", "Memory")
             : property === "diskAsPercent" ? i18nc("@title:menu", "Disk") : i18nc("@title:menu", "Network")
        MenuItem {
            text: i18nc("@option:radio how to show figures", "Percents")
            checkable: true
            autoExclusive: true
            checked: values.model[units.property]
            onTriggered: values.model[units.property] = true
        }
        MenuItem {
            text: i18nc("@option:radio how to show figures", "Values")
            checkable: true
            autoExclusive: true
            checked: !values.model[units.property]
            onTriggered: values.model[units.property] = false
        }
    }
    UnitsMenu { property: "memoryAsPercent" }
    UnitsMenu { property: "diskAsPercent" }
    UnitsMenu { property: "networkAsPercent" }
}
