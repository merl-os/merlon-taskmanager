pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import org.taskmanager.core

/** How this program behaves. What is chosen is kept in Options. */
FocusScope {
    id: page

    /** The pages that it can open with: id and title. */
    required property var pages

    /** @param part the card to open: "theme", "window" or "other" */
    function open(part: string) {
        const card = {theme, window: behaviour, other}[part];
        if (card) {
            card.expanded = true;
        }
    }

    readonly property var themes: [
        {value: "light", text: i18nc("@option:radio colours of the application", "Light")},
        {value: "dark", text: i18nc("@option:radio colours of the application", "Dark")},
        {value: "system", text: i18nc("@option:radio colours of the application", "Use system setting")},
    ]

    /** Bound to an option, whatever happens to it. */
    component OptionBox: SettingRow {
        id: line
        required property string option
        property alias text: box.text
        CheckBox {
            id: box
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, parent.width)
            checked: Options[line.option]
            onClicked: {
                Options.set(line.option, checked);
                checked = Qt.binding(() => Options[line.option]);
            }
        }
    }

    Label {
        id: title
        x: 28
        y: 8
        font.pointSize: Look.font.pointSize * 1.42
        font.weight: Font.DemiBold
        text: i18nc("@title page", "Settings")
    }
    Flickable {
        id: flickable
        anchors { left: parent.left; right: parent.right; top: title.bottom; bottom: parent.bottom; topMargin: 14 }
        contentHeight: cards.height + 28
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        ColumnLayout {
            id: cards
            x: 28
            width: Math.min(1000, flickable.width - 56)
            spacing: 4

            SettingCard {
                id: theme
                Layout.fillWidth: true
                glyph: "paint_brush"
                title: i18nc("@title:group", "App theme")
                description: i18nc("@info", "Select which app theme to display")
                value: page.themes.find(theme => theme.value === Options.theme)?.text ?? ""
                expandable: true

                Repeater {
                    model: page.themes
                    SettingRow {
                        id: choice
                        required property var modelData
                        required property int index
                        ruled: index === 0
                        implicitHeight: 42
                        RadioButton {
                            anchors.verticalCenter: parent.verticalCenter
                            autoExclusive: false
                            text: choice.modelData.text
                            checked: Options.theme === choice.modelData.value
                            onClicked: {
                                Options.set("theme", choice.modelData.value);
                                checked = Qt.binding(() => Options.theme === choice.modelData.value);
                            }
                        }
                    }
                }
            }
            SettingCard {
                Layout.fillWidth: true
                glyph: "home"
                title: i18nc("@title:group", "Default start page")
                description: i18nc("@info", "Choose which page Task Manager opens to")
                control: ComboBox {
                    implicitWidth: cards.width > 520 ? 206 : 134
                    Accessible.name: i18nc("@title:group", "Default start page")
                    model: page.pages.map(entry => ({value: entry.id, text: entry.title}))
                    chosen: Options.startPage
                    onPicked: value => Options.set("startPage", value)
                }
            }
            SettingCard {
                Layout.fillWidth: true
                glyph: "startup"
                title: i18nc("@title:group", "Real time update speed")
                description: i18nc("@info", "Choose how often to update the system resource usage report")
                control: ComboBox {
                    Accessible.name: i18nc("@title:group", "Real time update speed")
                    model: [
                        {value: "high", text: i18nc("@item:inlistbox how often it is updated", "High")},
                        {value: "normal", text: i18nc("@item:inlistbox how often it is updated", "Normal")},
                        {value: "low", text: i18nc("@item:inlistbox how often it is updated", "Low")},
                        {value: "paused", text: i18nc("@item:inlistbox how often it is updated", "Paused")},
                    ]
                    chosen: Options.speed
                    onPicked: value => Options.set("speed", value)
                }
            }
            SettingCard {
                id: behaviour
                Layout.fillWidth: true
                glyph: "window_multiple"
                title: i18nc("@title:group", "Window management")
                description: i18nc("@info", "Specify default Task Manager window behavior")
                expandable: true

                OptionBox {
                    option: "keepAbove"
                    text: i18nc("@option:check", "Always on top")
                }
                OptionBox {
                    ruled: false
                    option: "minimizeOnUse"
                    text: i18nc("@option:check when it takes you to another window", "Minimize on use")
                }
                OptionBox {
                    ruled: false
                    enabled: Tray.available
                    option: "hideMinimized"
                    text: i18nc("@option:check", "Hide when minimized")
                }
            }
            SettingCard {
                id: other
                Layout.fillWidth: true
                glyph: "apps_list_detail"
                title: i18nc("@title:group", "Other options")
                description: i18nc("@info", "Show full account name, show history for all processes, confirmation dialog settings")
                expandable: true

                OptionBox {
                    option: "accountNames"
                    text: i18nc("@option:check", "Show full account name")
                }
                OptionBox {
                    option: "allHistory"
                    text: i18nc("@option:check", "Show history for all processes")
                }
                OptionBox {
                    option: "askEfficiency"
                    text: i18nc("@option:check", "Ask me before applying Efficiency mode")
                }
            }
        }
    }
    ThinScrollBar {
        anchors { right: parent.right; top: flickable.top; bottom: parent.bottom }
        position: flickable.contentHeight > 0 ? flickable.contentY / flickable.contentHeight : 0
        size: flickable.contentHeight > 0 ? flickable.height / flickable.contentHeight : 1
        onMoved: position => flickable.contentY = position * flickable.contentHeight
    }
}
