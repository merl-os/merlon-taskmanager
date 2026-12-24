import QtQuick
import QtQuick.Layouts
import org.taskmanager.core

/** Which processors can run a process. */
Dialog {
    id: dialog

    property string name
    property var process: ({})
    property var chosen: []
    readonly property int count: Actions.processors()

    /** @param process a map with its pid and startTime */
    function ask(name: string, process: var) {
        dialog.name = name;
        dialog.process = process;
        chosen = Actions.affinity(process);
        open();
    }

    title: i18nc("@title:window", "Processor affinity")
    acceptText: i18nc("@action:button", "OK")
    canAccept: chosen.length > 0
    onAccepted: Actions.setAffinity(process, chosen)

    Label {
        Layout.fillWidth: true
        text: i18nc("@info", "Which processors are allowed to run “%1”?", dialog.name)
        wrapMode: Text.Wrap
        elide: Text.ElideNone
    }
    CheckList {
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(260, (dialog.parent?.height ?? 600) - 260)
        entries: {
            const entries = [{text: i18nc("@option:check", "All processors"), checked: dialog.chosen.length === dialog.count}];
            for (let i = 0; i < dialog.count; ++i) {
                entries.push({text: i18nc("@option:check a processor and its number", "CPU %1", i), checked: dialog.chosen.includes(i)});
            }
            return entries;
        }
        onToggled: index => {
            if (index === 0) {
                dialog.chosen = dialog.chosen.length === dialog.count ? [] : Array.from({length: dialog.count}, (_, i) => i);
            } else {
                const processor = index - 1;
                dialog.chosen = dialog.chosen.includes(processor) ? dialog.chosen.filter(other => other !== processor)
                                                                  : dialog.chosen.concat([processor]);
            }
        }
    }
}
