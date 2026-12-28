pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as QQC2
import org.taskmanager.core

FocusScope {
    id: page

    required property RunDialog runDialog
    property string currentId: Settings.value("Resource", "cpu")
    readonly property Resource current: Performance.resources.find(resource => resource.id === currentId) ?? Performance.resources[0] ?? null

    /** What PlasmaCenter, or Plasma, says about each kind of resource. */
    readonly property var links: ({
        [Resource.Cpu]: {module: "kcm_cpu", text: i18nc("@action:button", "More about the processor")},
        [Resource.Memory]: {module: "kcm_memory", text: i18nc("@action:button", "More about the memory")},
        [Resource.Disk]: {module: "kcm_disks", text: i18nc("@action:button", "More about the disks")},
        [Resource.Network]: {module: "kcm_networkmanagement", text: i18nc("@action:button", "Network settings")},
        [Resource.Gpu]: {module: "kcm_vulkan", text: i18nc("@action:button", "More about the graphics cards")},
    })
    readonly property var link: {
        const link = links[current?.kind] ?? null;
        return link && Actions.hasSettings(link.module) ? link : null;
    }

    /** @param part "cpu", "memory", or the beginning of the name of one of several: "gpu", "disk:sda" */
    function open(part: string) {
        const found = Performance.resources.find(resource => resource.id.startsWith(part));
        if (found) {
            currentId = found.id;
        } else {
            wanted = part;
        }
    }
    property string wanted

    onCurrentIdChanged: Settings.setValue("Resource", currentId)
    Connections {
        target: Performance
        function onResourcesChanged() {
            if (page.wanted) {
                const part = page.wanted;
                page.wanted = "";
                page.open(part);
            }
        }
    }

    PageHeader {
        id: header
        width: parent.width
        title: i18nc("@title page", "Performance")

        CommandButton {
            icon.name: "system-run"
            compact: header.compact
            text: i18nc("@action:button", "Run new task")
            onClicked: page.runDialog.open()
        }
        CommandSeparator {}
        IconButton {
            id: more
            icon.name: "overflow-menu"
            text: i18nc("@action:button", "See more")
            onClicked: menu.popup(more, more.width - menu.implicitWidth, more.height + 4)
        }
    }

    ListView {
        id: list
        anchors { left: parent.left; top: header.bottom; bottom: parent.bottom; topMargin: 8 }
        width: Math.min(219, parent.width * 0.34)
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        focus: true
        activeFocusOnTab: true
        model: Performance.resources
        currentIndex: Performance.resources.indexOf(page.current)
        Keys.onUpPressed: if (currentIndex > 0) page.currentId = Performance.resources[currentIndex - 1].id
        Keys.onDownPressed: if (currentIndex < count - 1) page.currentId = Performance.resources[currentIndex + 1].id

        delegate: ResourceItem {
            required property Resource modelData
            width: list.width
            resource: modelData
            current: page.current === modelData
            onClicked: {
                page.currentId = modelData.id;
                list.forceActiveFocus();
            }
        }
    }
    ResourceView {
        id: view
        anchors { left: list.right; right: parent.right; top: header.bottom; bottom: parent.bottom }
        resource: page.current
        link: page.link
        logical: Settings.value("LogicalProcessors", false)
        kernelTimes: Settings.value("KernelTimes", false)
        onMenuRequested: menu.popup()
    }

    Menu {
        id: menu
        /** Only the processor can be drawn in several ways. */
        readonly property bool cpu: page.current?.kind === Resource.Cpu

        function chooseGraph(logical: bool) {
            view.logical = logical;
            Settings.setValue("LogicalProcessors", logical);
        }

        MenuItem {
            text: i18nc("@option:radio graph of the processor", "Overall utilization")
            visible: menu.cpu
            checkable: true
            autoExclusive: true
            checked: !view.logical
            onTriggered: menu.chooseGraph(false)
        }
        MenuItem {
            text: i18nc("@option:radio graph of the processor", "Logical processors")
            visible: menu.cpu
            checkable: true
            autoExclusive: true
            checked: view.logical
            onTriggered: menu.chooseGraph(true)
        }
        MenuItem {
            text: i18nc("@option:check graph of the processor", "Show kernel times")
            visible: menu.cpu
            checkable: true
            checked: view.kernelTimes
            onTriggered: {
                view.kernelTimes = !view.kernelTimes;
                Settings.setValue("KernelTimes", view.kernelTimes);
            }
        }
        QQC2.MenuSeparator {
            visible: menu.cpu
        }
        MenuItem {
            visible: page.link !== null
            text: page.link?.text ?? ""
            onTriggered: Actions.openSettings(page.link.module)
        }
        MenuItem {
            text: i18nc("@action:inmenu", "Copy")
            onTriggered: Actions.copy(page.current.toText())
        }
    }
}
