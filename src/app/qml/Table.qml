pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Window
import org.taskmanager.core

/** The table of a page: header, rows, selection, keys and scroll bars. It remembers how it was left. */
FocusScope {
    id: table

    /** A TableModel. It only works while the table can be seen. */
    required property var model
    /** What the names of its settings begin with. */
    property string settings
    /**
     * Every column there is, in the order of Windows: id (which is also its role), column (its
     * number in the model), title and width; figures if it goes to the right, and fixed if it
     * cannot be hidden.
     */
    required property list<var> allColumns
    required property var initialColumns
    /** Like the old lists, which Windows keeps in "Details" and "Services". */
    property bool dense: false
    property int rowHeight: 30
    property int headerHeight: 55
    signal rowMenuRequested()
    signal headerMenuRequested(string id)
    signal endRequested()
    signal opened()

    property var shown: Settings.value(`${settings}Columns`, initialColumns)
    property var widths: {
        const result = {};
        for (const column of allColumns) {
            result[column.id] = Settings.value(`${settings}Width-${column.id}`, column.width);
        }
        return result;
    }
    readonly property var columns: allColumns.filter(column => column.fixed || shown.includes(column.id))
    readonly property real columnsWidth: columns.reduce((sum, column) => sum + widths[column.id], 0)
    readonly property bool listFocused: list.activeFocus
    readonly property alias count: list.count

    function setShown(id: string, visible: bool) {
        shown = visible ? shown.concat([id]) : shown.filter(other => other !== id);
        Settings.setValue(`${settings}Columns`, shown);
    }
    function setWidth(id: string, width: real) {
        widths = Object.assign({}, widths, {[id]: Math.round(width)});
    }
    function focusList() {
        list.forceActiveFocus();
    }
    /** Takes the view to the chosen row. */
    function reveal() {
        focusList();
        if (model.selectedRow >= 0) {
            list.forceLayout();
            list.positionViewAtIndex(model.selectedRow, ListView.Center);
            list.place = list.contentY - list.originY;
        }
    }

    Component.onCompleted: model.setSort(Settings.value(`${settings}SortColumn`, 0), Settings.value(`${settings}SortDescending`, false))
    Binding {
        target: table.model
        property: "active"
        // Hiding the window does not hide what is inside.
        value: table.visible && (table.Window.window?.visible ?? false)
    }

    Flickable {
        id: sideways
        anchors.fill: parent
        contentWidth: Math.max(width, table.columnsWidth)
        contentHeight: height
        flickableDirection: Flickable.HorizontalFlick
        boundsBehavior: Flickable.StopAtBounds
        interactive: contentWidth > width
        clip: true

        TableHeader {
            id: titles
            width: sideways.contentWidth
            height: table.headerHeight
            table: table
        }

        ListView {
            id: list
            objectName: "table"

            property real place: 0
            property string activeKey

            anchors { top: titles.bottom; bottom: parent.bottom }
            width: sideways.contentWidth
            clip: true
            focus: true
            activeFocusOnTab: true
            model: table.model
            reuseItems: true
            boundsBehavior: Flickable.StopAtBounds
            // The page is what moves, not whoever is dragging over a row.
            interactive: false

            delegate: TableRow {
                width: list.width
                table: table
            }

            Keys.onUpPressed: table.model.selectNext(-1)
            Keys.onDownPressed: table.model.selectNext(1)
            Keys.onLeftPressed: table.model.setExpanded?.(table.model.selectedKey, false)
            Keys.onRightPressed: table.model.setExpanded?.(table.model.selectedKey, true)
            Keys.onReturnPressed: table.model.toggle?.(table.model.selectedKey)
            Keys.onDeletePressed: table.endRequested()
            Keys.onMenuPressed: if (table.model.selectedKey) table.rowMenuRequested()

            // When the rows change places, stay where the user left it and do not follow them.
            function goTo(y: real) {
                contentY = Math.max(originY, Math.min(y, originY + contentHeight - height));
                place = contentY - originY;
            }
            Connections {
                target: table.model
                function onUpdated() {
                    list.forceLayout();
                    list.contentY = Math.max(list.originY, Math.min(list.place + list.originY, list.originY + list.contentHeight - list.height));
                }
                function onSortChanged() {
                    Settings.setValue(`${table.settings}SortColumn`, table.model.sortColumn);
                    Settings.setValue(`${table.settings}SortDescending`, table.model.sortDescending);
                    list.goTo(list.originY);
                }
                function onSelectionChanged() {
                    if (table.activeFocus && table.model.selectedRow >= 0 && !table.model.frozen && list.activeKey !== table.model.selectedKey) {
                        list.activeKey = table.model.selectedKey;
                        list.positionViewAtIndex(table.model.selectedRow, ListView.Contain);
                        list.place = list.contentY - list.originY;
                    }
                }
            }

            WheelHandler {
                target: null
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: event => {
                    const pixels = event.pixelDelta.y !== 0 ? event.pixelDelta.y : event.angleDelta.y / 120 * 90;
                    list.goTo(list.contentY - pixels);
                }
            }
            TapHandler {
                // Below the last row.
                onTapped: eventPoint => {
                    list.forceActiveFocus();
                    if (list.indexAt(1, eventPoint.position.y + list.contentY) < 0) {
                        table.model.select("");
                    }
                }
            }
        }
    }
    ThinScrollBar {
        anchors { right: parent.right; top: parent.top; topMargin: titles.height; bottom: parent.bottom; bottomMargin: 2 }
        position: list.contentHeight > 0 ? (list.contentY - list.originY) / list.contentHeight : 0
        size: list.contentHeight > 0 ? list.height / list.contentHeight : 1
        onMoved: position => list.goTo(list.originY + position * list.contentHeight)
    }
    ThinScrollBar {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; rightMargin: 12 }
        vertical: false
        position: sideways.contentX / sideways.contentWidth
        size: sideways.width / sideways.contentWidth
        onMoved: position => sideways.contentX = position * sideways.contentWidth
    }

    Label {
        anchors.centerIn: parent
        visible: list.count === 0 && table.model.filter.length > 0
        dim: true
        text: i18nc("@info", "Nothing matches “%1”", table.model.filter)
    }
}
