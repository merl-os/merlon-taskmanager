import QtQuick
import QtQuick.Layouts
import org.taskmanager.core

Item {
    id: rail

    property string page
    property bool expanded: false
    signal opened(string page)

    readonly property list<var> pages: [
        {id: "processes", glyph: "view-process-all", title: i18nc("@title page", "Processes")},
        {id: "performance", glyph: "view-statistics", title: i18nc("@title page", "Performance")},
        {id: "history", glyph: "view-history", title: i18nc("@title page", "App history")},
        {id: "startup", glyph: "speedometer", title: i18nc("@title page", "Startup apps")},
        {id: "users", glyph: "system-users", title: i18nc("@title page", "Users")},
        {id: "details", glyph: "format-list-unordered", title: i18nc("@title page", "Details")},
        {id: "services", glyph: "plugins", title: i18nc("@title page", "Services")},
    ]

    implicitWidth: expanded ? 215 : 52
    clip: true
    Behavior on implicitWidth {
        NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 5
        anchors.rightMargin: 5
        anchors.topMargin: 5
        anchors.bottomMargin: 7
        spacing: 4.5

        NavItem {
            implicitWidth: 42
            glyph: "application-menu"
            text: rail.expanded ? i18nc("@action:button", "Close the navigation bar") : i18nc("@action:button", "Open the navigation bar")
            onClicked: rail.expanded = !rail.expanded
        }
        // With a short window they do not all fit.
        Flickable {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentHeight: items.height
            clip: true
            interactive: contentHeight > height
            boundsBehavior: Flickable.StopAtBounds
            onHeightChanged: reveal()

            function reveal() {
                const item = repeater.itemAt(rail.pages.findIndex(page => page.id === rail.page));
                if (item) {
                    contentY = Math.max(0, Math.min(item.y, Math.max(contentY, item.y + item.height - height)));
                }
            }
            Connections {
                target: rail
                function onPageChanged() {
                    list.reveal();
                }
            }

            Column {
                id: items
                width: list.width
                spacing: 4.5
                Repeater {
                    id: repeater
                    model: rail.pages
                    NavItem {
                        required property var modelData
                        width: items.width
                        glyph: modelData.glyph
                        text: modelData.title
                        expanded: rail.expanded
                        current: rail.page === modelData.id
                        onClicked: rail.opened(modelData.id)
                    }
                }
            }
        }
        NavItem {
            Layout.fillWidth: true
            glyph: "configure"
            text: i18nc("@title page", "Settings")
            expanded: rail.expanded
            current: rail.page === "settings"
            onClicked: rail.opened("settings")
        }
    }
}
