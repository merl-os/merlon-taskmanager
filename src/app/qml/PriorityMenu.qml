import QtQuick
import org.taskmanager.core

/** What an application gets when others want the same: the priority of all of it, and not that of one process. */
Menu {
    id: priorities

    /** That of a ProcessModel. */
    required property var selection

    title: i18nc("@title:menu", "Set priority")

    component PriorityItem: MenuItem {
        required property int priority
        text: Details.priorityName(priority)
        checkable: true
        autoExclusive: true
        checked: priorities.selection.priority === priority
        enabled: priorities.selection.canPrioritize ?? false
        onTriggered: {
            if (priority !== priorities.selection.priority) {
                Actions.setUnitPriority(priorities.selection.units, priority);
            }
        }
    }
    PriorityItem { priority: DetailsModel.High }
    PriorityItem { priority: DetailsModel.AboveNormal }
    PriorityItem { priority: DetailsModel.Normal }
    PriorityItem { priority: DetailsModel.BelowNormal }
    PriorityItem { priority: DetailsModel.Low }
    PriorityItem { priority: DetailsModel.Idle }
}
