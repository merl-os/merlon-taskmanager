import QtQuick
import QtQuick.Window
import org.kde.kirigami as Kirigami
import org.taskmanager.core

Window {
    id: window

    property string page: "processes"
    readonly property list<var> tables: [Processes, Users, Details, Startup, Services, AppHistory]
    property bool wasMaximized: false
    readonly property bool maximized: visibility === Window.Maximized || visibility === Window.FullScreen

    /** @param where a page, and after a slash one of its parts */
    function open(where: string) {
        const [name, part] = where.split("/");
        const pages = {processes, performance, history, startup, users, details, services, settings};
        if (!pages[name]) {
            return;
        }
        page = name;
        if (part) {
            title.searchText = ""; // it could be hiding it
            pages[name].item.open?.(part);
        }
    }

    /** Back from wherever it was. */
    function bring() {
        if (visibility === Window.Hidden && wasMaximized) {
            showMaximized();
        } else if (visibility === Window.Hidden || visibility === Window.Minimized) {
            showNormal();
        }
        raise();
        requestActivate();
    }
    /** Leaves the icon beside the clock to find it again. */
    function hideAway() {
        wasMaximized = maximized;
        hide();
    }
    function putAway() {
        if (Options.hideMinimized && Tray.available) {
            hideAway();
        } else {
            showMinimized();
        }
    }

    width: Settings.value("Width", 960)
    height: Settings.value("Height", 620)
    minimumWidth: 480
    minimumHeight: 380
    title: i18nc("@title:window", "Task Manager")
    color: "transparent"
    // Its title bar has a search box, which no decoration can have.
    flags: Qt.Window | Qt.FramelessWindowHint

    onClosing: {
        if (!maximized) {
            Settings.setValue("Width", width);
            Settings.setValue("Height", height);
        }
        Qt.quit();
    }
    Component.onCompleted: open(Options.startPage)

    // What is chosen in "Settings".
    Binding { target: Appearance; property: "theme"; value: Options.theme }
    Binding { target: Pace; property: "interval"; value: Options.interval }
    Binding { target: Pace; property: "powerShown"; value: window.page === "performance" && performance.item?.current?.kind === Resource.Gpu }
    Binding { target: Windows; property: "keepAbove"; value: Options.keepAbove }
    Binding { target: Users; property: "accountNames"; value: Options.accountNames }
    Binding { target: Details; property: "accountNames"; value: Options.accountNames }
    Binding { target: AppHistory; property: "allProcesses"; value: Options.allHistory }
    Connections {
        target: Windows
        function onSwitched() {
            if (Options.minimizeOnUse) {
                window.putAway();
            }
        }
        // From the panel, or from wherever it is done.
        function onMinimized() {
            if (Options.hideMinimized && Tray.available) {
                window.hideAway();
            }
        }
    }
    Connections {
        target: Tray
        function onOpenRequested() {
            window.bring();
        }
        function onQuitRequested() {
            window.close();
        }
    }

    WindowFrame {
        id: frame
        window: window
        shadow: !window.maximized
        onControlHeldChanged: {
            for (const table of window.tables) {
                table.frozen = controlHeld;
            }
        }
    }

    Shortcut {
        sequences: [StandardKey.Find]
        onActivated: {
            if (!title.searchVisible) {
                window.page = "processes";
            }
            title.focusSearch();
        }
    }
    Shortcut {
        sequences: [StandardKey.Refresh]
        onActivated: Pace.refresh()
    }
    Shortcut {
        sequence: "Alt+N"
        onActivated: run.open()
    }

    Rectangle {
        id: back

        // Of the theme; the rest of the files take them from Look. The accent is that of the focus
        // because that of the selection fades when the window is not the active one.
        Kirigami.Theme.inherit: false
        Kirigami.Theme.colorSet: Kirigami.Theme.Window

        anchors.fill: parent
        radius: window.maximized ? 0 : Look.radius
        color: Look.window

        Binding { target: Look; property: "ink"; value: back.Kirigami.Theme.textColor }
        Binding { target: Look; property: "accent"; value: Appearance.accent.valid ? Appearance.accent : back.Kirigami.Theme.focusColor }
        Binding { target: Look; property: "window"; value: back.Kirigami.Theme.backgroundColor }
        Binding { target: Look; property: "negative"; value: back.Kirigami.Theme.negativeTextColor }
        Binding { target: Look; property: "font"; value: back.Kirigami.Theme.defaultFont }
        Binding { target: Look; property: "smallFont"; value: back.Kirigami.Theme.smallFont }
        Binding { target: Look; property: "view"; value: card.Kirigami.Theme.backgroundColor }

        TitleBar {
            id: title
            width: parent.width
            target: window
            maximized: window.maximized
            // Windows hides it where there is nothing to search.
            searchVisible: window.page !== "performance" && window.page !== "settings"
            onMinimizeRequested: window.putAway()
            onSearchTextChanged: {
                for (const table of window.tables) {
                    table.filter = searchText;
                }
            }
        }
        NavRail {
            id: rail
            anchors { left: parent.left; top: title.bottom; bottom: parent.bottom }
            page: window.page
            expanded: Settings.value("NavigationOpen", false)
            onExpandedChanged: Settings.setValue("NavigationOpen", expanded)
            onOpened: page => window.page = page
        }
        Rectangle {
            id: card

            Kirigami.Theme.inherit: false
            Kirigami.Theme.colorSet: Kirigami.Theme.View

            anchors { left: rail.right; top: title.bottom; right: parent.right; bottom: parent.bottom }
            topLeftRadius: 8
            bottomRightRadius: back.radius
            // "Settings" has cards of its own.
            color: window.page === "settings" ? "transparent" : Look.view
            border.width: window.page === "settings" ? 0 : 1
            border.color: Look.line
            clip: true

            Page {
                id: processes
                anchors.fill: parent
                anchors.margins: 1
                open: window.page === "processes"
                sourceComponent: ProcessesPage {
                    runDialog: run
                    confirmDialog: confirm
                    onOpened: where => window.open(where)
                }
            }
            Page {
                id: performance
                anchors.fill: parent
                anchors.margins: 1
                open: window.page === "performance"
                sourceComponent: PerformancePage {
                    runDialog: run
                }
            }
            Page {
                id: history
                anchors.fill: parent
                anchors.margins: 1
                open: window.page === "history"
                sourceComponent: HistoryPage {
                    runDialog: run
                    confirmDialog: confirm
                }
            }
            Page {
                id: startup
                anchors.fill: parent
                anchors.margins: 1
                open: window.page === "startup"
                sourceComponent: StartupPage {}
            }
            Page {
                id: users
                anchors.fill: parent
                anchors.margins: 1
                open: window.page === "users"
                sourceComponent: UsersPage {
                    runDialog: run
                    confirmDialog: confirm
                    onOpened: where => window.open(where)
                }
            }
            Page {
                id: details
                anchors.fill: parent
                anchors.margins: 1
                open: window.page === "details"
                sourceComponent: DetailsPage {
                    runDialog: run
                    confirmDialog: confirm
                    onOpened: where => window.open(where)
                }
            }
            Page {
                id: services
                anchors.fill: parent
                anchors.margins: 1
                open: window.page === "services"
                sourceComponent: ServicesPage {
                    runDialog: run
                    confirmDialog: confirm
                    onOpened: where => window.open(where)
                }
            }
            Page {
                id: settings
                anchors.fill: parent
                open: window.page === "settings"
                sourceComponent: SettingsPage {
                    pages: rail.pages
                }
            }
        }

        // Around everything, like the line that the decoration draws.
        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            visible: !window.maximized
            color: "transparent"
            border.width: 1
            border.color: Look.dark ? Qt.alpha("white", window.active ? 0.20 : 0.13) : Qt.alpha("black", window.active ? 0.20 : 0.13)
        }
        ResizeHandles {
            anchors.fill: parent
            target: window
            enabled: !window.maximized
        }
    }

    RunDialog {
        id: run
    }
    ConfirmDialog {
        id: confirm
    }
    Notice {
        id: notice
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 24 }
    }
    Connections {
        target: Actions
        function onFailed(message) {
            notice.show(message);
        }
    }
}
