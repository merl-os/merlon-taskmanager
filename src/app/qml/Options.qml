pragma Singleton

import QtQuick
import org.taskmanager.core

/** What is chosen in "Settings". Main.qml takes it to where it is needed. */
QtObject {
    id: options

    property string theme: Settings.value("Theme", "system")
    property string startPage: Settings.value("StartPage", "processes")
    property string speed: Settings.value("Speed", "normal")
    property bool keepAbove: Settings.value("KeepAbove", false)
    property bool minimizeOnUse: Settings.value("MinimizeOnUse", false)
    property bool hideMinimized: Settings.value("HideMinimized", false)
    property bool accountNames: Settings.value("AccountNames", false)
    property bool allHistory: Settings.value("AllHistory", false)
    property bool askEfficiency: Settings.value("AskEfficiency", true)

    /** ms between one reading and the next. */
    readonly property int interval: ({high: 500, normal: 1000, low: 4000, paused: 0})[speed] ?? 1000

    /** @param name of one of these properties */
    function set(name: string, value: var) {
        options[name] = value;
        Settings.setValue(name.charAt(0).toUpperCase() + name.slice(1), value);
    }
}
