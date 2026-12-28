import QtQuick
import QtQuick.Controls as QQC2

QQC2.Menu {
    margins: 6
    overlap: 4
    delegate: MenuItem {}
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 90 }
    }
}
