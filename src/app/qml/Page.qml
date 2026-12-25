import QtQuick

/** The place of a page, which is not made until the first time that it is opened. Then it stays. */
Loader {
    required property bool open

    function make() {
        active = active || open;
    }

    visible: open
    active: false
    onOpenChanged: make()
    Component.onCompleted: make()
}
