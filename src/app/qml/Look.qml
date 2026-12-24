pragma Singleton

import QtQuick

/**
 * Colours and measures. Those of the theme are filled in by Main.qml, because Kirigami.Theme only
 * works in items that are in a window.
 */
QtObject {
    property color ink: "black"
    property color accent: "#0067c0"
    property color window: "#f3f3f3"
    property color view: "white"
    property color negative: "#c42b1c"
    property font font
    property font smallFont
    /** Of the table and the commands: in Windows it is between the other two. */
    readonly property real tableSize: font.pointSize * 0.93

    readonly property bool dark: ink.hslLightness > 0.5
    readonly property color dimInk: Qt.alpha(ink, dark ? 0.72 : 0.62)
    readonly property color line: Qt.alpha(ink, dark ? 0.09 : 0.09)
    readonly property color hover: Qt.alpha(ink, 0.05)
    readonly property color pressed: Qt.alpha(ink, 0.03)
    /** What menus and dialogs are made of. */
    readonly property color raised: dark ? Qt.lighter(view, 1.12) : "#fbfbfb"
    readonly property color raisedLine: dark ? Qt.alpha("black", 0.5) : Qt.alpha("black", 0.12)
    readonly property real disabled: 0.38

    readonly property int titleBar: 56
    readonly property int radius: 8

    /** Background of a cell, from 0 (nothing to see) to 1. */
    function heat(level: real): color {
        return Qt.alpha(accent, dark ? 0.09 + 0.55 * level : 0.08 + 0.50 * level);
    }

    /** Line of a graph, by Resource.kind. Windows gives each kind its own. */
    function resource(kind: int): color {
        const colors = dark ? ["#4cc2e8", "#5ea0f2", "#8dc651", "#f0708f", "#b886f2"]
                            : ["#1787a8", "#2f74d0", "#5a9425", "#c4315a", "#8640d0"];
        return colors[kind];
    }
}
