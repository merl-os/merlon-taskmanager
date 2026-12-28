import QtQuick
import QtQuick.Controls as QQC2

/** What something is called or does, under it. */
QQC2.ToolTip {
    y: parent ? parent.height + 6 : 0
    margins: 6
    delay: 600
    font: Look.smallFont
}
