import QtQuick
import org.taskmanager.core

/** What is done with an application, asking first when it is not to be taken lightly. */
QtObject {
    required property ConfirmDialog dialog

    /** @param chosen the selection of a ProcessModel */
    function end(chosen: var) {
        if (!chosen.canEnd) {
            return;
        }
        const end = () => Actions.end(chosen.processes);
        if (chosen.critical) {
            dialog.ask(i18nc("@title:window", "Do you want to end “%1”?", chosen.name),
                       i18nc("@info", "It is part of the system. Ending it may close your session, lose what you have not saved or leave something not working until you restart."),
                       i18nc("@action:button", "End process"), end);
        } else {
            end();
        }
    }
    function toggleEfficiency(chosen: var) {
        if (!chosen.canThrottle) {
            return;
        }
        if (chosen.efficient) {
            Actions.setEfficient(chosen.units, false);
            return;
        }
        if (!Options.askEfficiency) {
            Actions.setEfficient(chosen.units, true);
            return;
        }
        dialog.ask(i18nc("@title:window", "Turn on efficiency mode for “%1”?", chosen.name),
                   i18nc("@info", "It will only use the processor and the disks when nobody else needs them. That saves power and makes the rest respond better, but it may be slow or stop responding."),
                   i18nc("@action:button", "Turn on efficiency mode"),
                   () => Actions.setEfficient(chosen.units, true));
    }
}
