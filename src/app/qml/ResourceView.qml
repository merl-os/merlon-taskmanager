pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import org.taskmanager.core

/** The page of a processor, a disk…: graphs and, under them, its figures. */
Item {
    id: view

    property Resource resource
    /** A graph for each processor instead of one for all. */
    property bool logical: false
    property bool kernelTimes: false
    /** Where there is more about it: {module, text}, or null if it is not installed. */
    property var link: null
    signal menuRequested()

    readonly property int kind: resource?.kind ?? Resource.Cpu
    readonly property color line: Look.resource(kind)
    readonly property bool isGpu: kind === Resource.Gpu
    readonly property bool showsCells: isGpu || (kind === Resource.Cpu && logical)
    readonly property int cellCount: resource?.cells.length ?? 0

    Flickable {
        id: flickable
        anchors.fill: parent
        contentHeight: column.height + 24
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        TapHandler {
            acceptedButtons: Qt.RightButton
            onTapped: view.menuRequested()
        }

        ColumnLayout {
            id: column
            x: 26
            y: 14
            width: parent.width - x - 26
            // The graphs take what the figures leave.
            height: Math.max(implicitHeight, flickable.height - 24)
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                spacing: 24
                Label {
                    id: title
                    font.pointSize: Look.font.pointSize * 2
                    text: view.resource?.title ?? ""
                    Layout.fillWidth: true
                    Layout.maximumWidth: implicitWidth + 1
                    Layout.minimumWidth: Math.min(implicitWidth, 120)
                }
                Label {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignBaseline
                    horizontalAlignment: Text.AlignRight
                    font.pointSize: Look.font.pointSize * 1.14
                    text: view.resource?.model ?? ""
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 6
                visible: view.kind === Resource.Cpu && view.logical
                Label {
                    Layout.fillWidth: true
                    small: true
                    dim: true
                    text: i18nc("@label of a graph, and how much time there is in it", "% Utilization over %1", Pace.span)
                }
                Label {
                    small: true
                    dim: true
                    text: view.resource?.graphs[0]?.ceiling ?? ""
                }
            }
            GridLayout {
                id: grid
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.topMargin: 4
                visible: view.showsCells
                // As square as Windows does it: 24 processors in six columns.
                columns: view.isGpu ? 2 : Math.ceil(Math.sqrt(view.cellCount * 1.4))
                columnSpacing: view.isGpu ? 14 : 5
                rowSpacing: view.isGpu ? 8 : 5
                uniformCellWidths: true
                uniformCellHeights: true

                Repeater {
                    model: view.showsCells ? view.resource?.cells ?? [] : []
                    Item {
                        id: cell
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: view.isGpu ? 72 : 34
                        Layout.preferredHeight: view.isGpu ? 60 : 40

                        Label {
                            id: name
                            anchors { left: parent.left; right: load.left }
                            visible: view.isGpu
                            small: true
                            dim: true
                            text: cell.modelData.label
                        }
                        Label {
                            id: load
                            anchors.right: parent.right
                            visible: view.isGpu
                            small: true
                            dim: true
                            text: cell.modelData.current
                        }
                        Graph {
                            anchors.fill: parent
                            anchors.topMargin: view.isGpu ? name.height + 3 : 0
                            history: cell.modelData
                            line: view.line
                            grid: Qt.alpha(Look.ink, 0.07)
                            frame: Qt.alpha(Look.ink, 0.42)
                            detailed: view.isGpu
                            secondVisible: view.kernelTimes
                        }
                        HoverHandler {
                            id: over
                        }
                        Tip {
                            visible: over.hovered && !view.isGpu
                            text: `${cell.modelData.label}: ${cell.modelData.current}`
                        }
                    }
                }
            }

            GraphBox {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.topMargin: 6
                // What it needs at least: it takes everything that is left.
                Layout.preferredHeight: view.isGpu ? 90 : 130
                visible: !(view.kind === Resource.Cpu && view.logical)
                history: view.resource?.graphs[0] ?? null
                line: view.line
                secondVisible: view.kind !== Resource.Cpu || view.kernelTimes
            }

            // How the memory is divided.
            ColumnLayout {
                Layout.fillWidth: true
                Layout.topMargin: 12
                spacing: 3
                visible: (view.resource?.parts.length ?? 0) > 0
                Label {
                    small: true
                    dim: true
                    text: i18nc("@label of a graph", "Memory composition")
                }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 44
                    color: "transparent"
                    border.width: 1
                    border.color: Qt.alpha(Look.ink, 0.42)

                    Row {
                        id: parts
                        anchors.fill: parent
                        anchors.margins: 1
                        Repeater {
                            model: view.resource?.parts ?? []
                            Rectangle {
                                id: part
                                required property var modelData
                                required property int index
                                width: parts.width * modelData.fraction
                                height: parts.height
                                color: Qt.alpha(view.line, [0.30, 0.55, 0.13, 0][index])
                                Rectangle {
                                    anchors.right: parent.right
                                    width: 1
                                    height: parent.height
                                    visible: part.index < 3
                                    color: view.line
                                }
                                HoverHandler {
                                    id: hover
                                }
                                Tip {
                                    visible: hover.hovered
                                    text: `${part.modelData.label} (${part.modelData.value})\n${part.modelData.explanation}`
                                }
                            }
                        }
                    }
                }
            }

            GraphBox {
                Layout.fillWidth: true
                Layout.topMargin: 10
                Layout.preferredHeight: 100
                visible: view.kind === Resource.Disk
                history: view.resource?.graphs[1] ?? null
                line: view.line
            }

            GridLayout {
                Layout.fillWidth: true
                Layout.topMargin: 14
                columns: width > 420 ? 2 : 1
                columnSpacing: 28
                rowSpacing: 12

                Flow {
                    id: figures
                    Layout.alignment: Qt.AlignTop
                    // As in Windows, two or three in a row.
                    Layout.preferredWidth: 296
                    Layout.maximumWidth: 296
                    Layout.fillWidth: true
                    spacing: 0
                    Repeater {
                        model: view.resource?.figures ?? []
                        Item {
                            id: figure
                            required property var modelData
                            required property int index
                            // The first two of a processor go in a row of their own.
                            readonly property bool endsRow: view.kind === Resource.Cpu && index === 1
                            readonly property bool lined: modelData.line !== undefined
                            // So that they make columns.
                            readonly property real slot: view.kind === Resource.Cpu ? 84 : 116
                            width: endsRow ? figures.width - 100 : Math.max(texts.x + texts.width + 14, slot)
                            height: texts.height + 9

                            // Which line of the graph it is.
                            Column {
                                y: 4
                                visible: figure.lined
                                spacing: figure.modelData.line === "dashed" ? 3 : 0
                                Repeater {
                                    model: figure.modelData.line === "dashed" ? 5 : 1
                                    Rectangle {
                                        width: 2
                                        height: figure.modelData.line === "dashed" ? 4 : texts.height - 8
                                        color: view.line
                                    }
                                }
                            }
                            Column {
                                id: texts
                                x: figure.lined ? 8 : 0
                                Label {
                                    small: true
                                    dim: true
                                    text: figure.modelData.label
                                }
                                Label {
                                    font.pointSize: Look.font.pointSize * 1.42
                                    text: figure.modelData.value
                                }
                            }
                        }
                    }
                }
                GridLayout {
                    Layout.alignment: Qt.AlignTop
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: 14
                    rowSpacing: 3
                    Repeater {
                        model: view.resource?.facts ?? []
                        Label {
                            required property var modelData
                            required property int index
                            Layout.row: index
                            Layout.column: 0
                            small: true
                            dim: true
                            text: modelData.label
                        }
                    }
                    LinkButton {
                        Layout.row: view.resource?.facts.length ?? 0
                        Layout.column: 0
                        Layout.columnSpan: 2
                        Layout.topMargin: 7
                        visible: view.link !== null
                        text: view.link?.text ?? ""
                        onClicked: Actions.openSettings(view.link.module)
                    }
                    Repeater {
                        model: view.resource?.facts ?? []
                        Label {
                            required property var modelData
                            required property int index
                            Layout.row: index
                            Layout.column: 1
                            Layout.fillWidth: true
                            small: true
                            text: modelData.value
                        }
                    }
                }
            }
        }
    }
    ThinScrollBar {
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
        position: flickable.contentHeight > 0 ? flickable.contentY / flickable.contentHeight : 0
        size: flickable.contentHeight > 0 ? flickable.height / flickable.contentHeight : 1
        onMoved: position => flickable.contentY = position * flickable.contentHeight
    }
}
