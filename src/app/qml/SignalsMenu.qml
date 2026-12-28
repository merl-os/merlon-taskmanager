import QtQuick
import QtQuick.Controls as QQC2
import org.taskmanager.core

/** The signals of the system: some end a process or suspend it, and what the others do is up to each program. */
Menu {
    id: signals

    /** That of a table with processes. */
    required property var selection
    required property TaskCommands commands

    title: i18nc("@title:menu", "Send signal")

    component SignalItem: MenuItem {
        required property int number
        required property string name
        required property string meaning
        enabled: signals.selection.canEnd ?? false
        text: `${name} – ${meaning}`
        onTriggered: signals.commands.send(signals.selection, number, name)
    }
    SignalItem {
        number: TaskActions.Terminate
        name: "SIGTERM"
        meaning: i18nc("@action:inmenu what the SIGTERM signal does", "ask it to end")
    }
    SignalItem {
        number: TaskActions.Kill
        name: "SIGKILL"
        meaning: i18nc("@action:inmenu what the SIGKILL signal does", "end it by force")
    }
    QQC2.MenuSeparator {}
    SignalItem {
        number: TaskActions.Suspend
        name: "SIGSTOP"
        meaning: i18nc("@action:inmenu what the SIGSTOP signal does", "suspend")
    }
    SignalItem {
        number: TaskActions.Resume
        name: "SIGCONT"
        meaning: i18nc("@action:inmenu what the SIGCONT signal does", "resume")
    }
    QQC2.MenuSeparator {}
    SignalItem {
        number: TaskActions.Interrupt
        name: "SIGINT"
        meaning: i18nc("@action:inmenu what the SIGINT signal does", "interrupt, like Ctrl+C")
    }
    SignalItem {
        number: TaskActions.Hangup
        name: "SIGHUP"
        meaning: i18nc("@action:inmenu what the SIGHUP signal does", "hang up, or read its settings again")
    }
    SignalItem {
        number: TaskActions.User1
        name: "SIGUSR1"
        meaning: i18nc("@action:inmenu what the SIGUSR1 and SIGUSR2 signals do", "up to the program")
    }
    SignalItem {
        number: TaskActions.User2
        name: "SIGUSR2"
        meaning: i18nc("@action:inmenu what the SIGUSR1 and SIGUSR2 signals do", "up to the program")
    }
}
