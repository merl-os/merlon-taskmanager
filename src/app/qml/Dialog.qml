import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts

/** A question over the window, with its buttons in a strip at the bottom. */
QQC2.Dialog {
    id: dialog

    property string acceptText
    property bool canAccept: true
    default property alias content: body.data

    parent: QQC2.Overlay.overlay
    x: Math.round((parent.width - width) / 2)
    y: Math.round((parent.height - height) / 2)
    width: Math.min(440, parent.width - 48)
    modal: true
    focus: true
    closePolicy: QQC2.Popup.CloseOnEscape

    // The window has round corners.
    QQC2.Overlay.modal: Rectangle {
        color: Qt.alpha("black", 0.3)
        radius: Look.radius
    }
    // The title is a question, and may need several lines.
    Binding {
        target: dialog.header
        property: "wrapMode"
        value: Text.Wrap
        when: dialog.header?.wrapMode !== undefined
    }
    contentItem: ColumnLayout {
        id: body
        spacing: 14
    }
    footer: QQC2.DialogButtonBox {
        id: buttons
        // Both as wide as they can be.
        readonly property real half: (availableWidth - spacing) / 2

        QQC2.Button {
            QQC2.DialogButtonBox.buttonRole: QQC2.DialogButtonBox.AcceptRole
            width: buttons.half
            highlighted: true
            // The box takes it away from its buttons, when it gets them and when it opens.
            onHighlightedChanged: highlighted = true
            enabled: dialog.canAccept
            text: dialog.acceptText
        }
        QQC2.Button {
            QQC2.DialogButtonBox.buttonRole: QQC2.DialogButtonBox.RejectRole
            width: buttons.half
            text: i18nc("@action:button", "Cancel")
        }
    }
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120 }
        NumberAnimation { property: "scale"; from: 1.04; to: 1; duration: 160; easing.type: Easing.OutCubic }
    }
}
