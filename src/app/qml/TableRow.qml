pragma ComponentBehavior: Bound

import QtQuick
import org.kde.kirigami as Kirigami
import org.taskmanager.core

/** A row of a Table: the title of a section, an application, one of its parts, a service… */
Item {
    id: row

    // While a row waits to be used again, there is nothing in it.
    required property var model
    /** The Table it belongs to. */
    required property var table

    readonly property bool section: model.kind === ProcessModel.SectionRow
    readonly property bool selected: !section && table.model.selectedKey === model.key

    /** Over the colour of the cells, but under what they say. */
    readonly property color tint: selected ? Qt.alpha(Look.accent, hover.hovered ? 0.26 : 0.20)
                                : hover.hovered ? Look.hover : "transparent"

    implicitHeight: section ? 42 : table.rowHeight

    HoverHandler {
        id: hover
        enabled: !row.section
    }
    TapHandler {
        enabled: !row.section
        // At once, without waiting to see if it is a double one.
        gesturePolicy: TapHandler.ReleaseWithinBounds
        onTapped: {
            row.table.model.select(row.model.key);
            row.table.focusList();
        }
        onDoubleTapped: {
            if (row.model.expandable) {
                row.table.model.toggle(row.model.key);
            } else {
                row.table.opened();
            }
        }
    }
    TapHandler {
        enabled: !row.section
        acceptedButtons: Qt.RightButton
        onTapped: {
            row.table.model.select(row.model.key);
            row.table.focusList();
            row.table.rowMenuRequested();
        }
    }

    Row {
        id: cells
        Repeater {
            model: row.table.columns

            Item {
                id: cell
                required property var modelData
                readonly property bool figures: modelData.figures ?? false

                width: row.table.widths[modelData.id]
                height: row.height

                Rectangle {
                    anchors.fill: parent
                    // Not all the tables have it.
                    readonly property real level: row.model[cell.modelData.id + "Heat"] ?? -1
                    visible: cell.figures && level >= 0 && !row.section && row.model.kind !== ProcessModel.WindowRow
                    color: Look.heat(Math.max(0, level))
                }
                Rectangle {
                    anchors.fill: parent
                    color: row.tint
                }
                Rectangle {
                    anchors.right: parent.right
                    width: 1
                    height: parent.height
                    color: Look.line
                }
                Loader {
                    anchors.fill: parent
                    sourceComponent: cell.modelData.id === "name" ? nameCell
                                   : cell.modelData.id === "status" && row.model.state !== undefined ? statusCell : textCell
                }
                Component {
                    id: textCell
                    Label {
                        leftPadding: row.table.dense ? 4 : 7
                        rightPadding: leftPadding
                        verticalAlignment: Text.AlignVCenter
                        horizontalAlignment: cell.figures ? Text.AlignRight : Text.AlignLeft
                        text: row.model[cell.modelData.id] ?? ""
                        font.pointSize: row.table.dense ? Look.smallFont.pointSize : Look.tableSize
                    }
                }
            }
        }
    }
    Component {
        id: nameCell
        Item {
            Label {
                x: 17
                width: parent.width - x - 6
                anchors.verticalCenter: parent.verticalCenter
                visible: row.section
                font.pointSize: Look.font.pointSize * 1.16
                text: i18nc("@title:group kind of processes and how many there are", "%1 (%2)", row.model.name, row.model.count)
            }
            Item {
                anchors.fill: parent
                visible: !row.section

                Glyph {
                    id: arrow
                    x: 17
                    anchors.verticalCenter: parent.verticalCenter
                    implicitWidth: 13
                    implicitHeight: 13
                    visible: row.model.expandable ?? false
                    name: row.model.expanded ? "chevron_down" : "chevron_right"
                    opacity: 0.75
                    TapHandler {
                        gesturePolicy: TapHandler.WithinBounds
                        margin: 8
                        onTapped: row.table.model.toggle(row.model.key)
                    }
                }
                Kirigami.Icon {
                    id: icon
                    x: row.table.dense ? 3 : row.model.inside ? 62 : 38
                    anchors.verticalCenter: parent.verticalCenter
                    width: row.table.dense ? 16 : 17
                    height: width
                    visible: row.model.kind !== ProcessModel.UserRow
                    source: row.model.icon || generic
                    fallback: generic
                    readonly property string generic: Qt.resolvedUrl(row.model.service ? "icons/color/service.svg" : "icons/color/program.svg")
                }
                Glyph {
                    anchors.fill: icon
                    visible: !icon.visible && !row.model.icon
                    name: "person"
                }
                Kirigami.ShadowedImage {
                    anchors.fill: icon
                    visible: !icon.visible && !!row.model.icon
                    radius: width / 2
                    fillMode: Image.PreserveAspectCrop
                    source: visible ? `file://${row.model.icon}` : ""
                    sourceSize: Qt.size(64, 64)
                }
                Label {
                    x: icon.x + (row.table.dense ? 18 : 24)
                    font.pointSize: row.table.dense ? Look.smallFont.pointSize : Look.tableSize
                    width: parent.width - x - 6
                    anchors.verticalCenter: parent.verticalCenter
                    text: (row.model.kind === ProcessModel.GroupRow || row.model.kind === ProcessModel.UserRow) && row.model.count > 1
                          ? i18nc("@item application and how many processes it has", "%1 (%2)", row.model.name, row.model.count) : row.model.name ?? ""
                }
            }
        }
    }
    Component {
        id: statusCell
        Item {
            readonly property int state: row.model.state ?? ProcessModel.Running
            visible: !row.section
            Glyph {
                anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                implicitWidth: 15
                implicitHeight: 15
                visible: parent.state !== ProcessModel.Running
                name: parent.state === ProcessModel.Efficient ? "leaf" : "pause"
                color: parent.state === ProcessModel.Efficient ? (Look.dark ? "#6ccb5f" : "#0f7b0f") : Look.ink
            }
            Label {
                x: 7
                width: parent.width - x - 28
                font.pointSize: Look.tableSize
                anchors.verticalCenter: parent.verticalCenter
                text: row.model.status ?? ""
            }
        }
    }

    // What is left after the last column.
    Rectangle {
        anchors { left: cells.right; right: parent.right }
        height: parent.height
        color: row.tint
    }
    Rectangle {
        anchors.fill: parent
        visible: row.selected && row.table.listFocused
        color: "transparent"
        border.width: 1
        border.color: Qt.alpha(Look.accent, 0.7)
    }
}
