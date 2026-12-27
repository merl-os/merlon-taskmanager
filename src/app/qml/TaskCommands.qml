import QtQuick
import org.taskmanager.core

/** What is done with an application or a process, asking first when it is not to be taken lightly. */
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
    /**
     * @param chosen the selection of a ProcessModel, or of the DetailsModel: that one does not say
     * what is critical, and its page always asks
     * @param signal a TaskActions.Signal
     */
    function send(chosen: var, signal: int, name: string) {
        if (!chosen.canEnd) {
            return;
        }
        const processes = chosen.processes;
        if (signal === TaskActions.Resume || !(chosen.critical ?? true)) {
            Actions.send(processes, signal);
            return;
        }
        dialog.ask(i18nc("@title:window %1 is the name of a signal", "Do you want to send %1 to “%2”?", name, chosen.name),
                   i18nc("@info", "Most programs end when they receive a signal, and what they have not saved is lost. If it is part of the system, it may become unstable or stop responding."),
                   i18nc("@action:button", "Send signal"), () => Actions.send(processes, signal));
    }
}
