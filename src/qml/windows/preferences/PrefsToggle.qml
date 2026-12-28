import QtQuick

Rectangle {
    id: root

    property bool checked: false
    signal clicked()

    function click() {
        if (enabled)
            clicked()
    }

    implicitWidth: 38
    implicitHeight: 22
    width: implicitWidth
    height: implicitHeight
    radius: 11
    opacity: enabled ? 1.0 : 0.55
    color: checked ? "#F0F0F0" : "#303030"
    border.width: 1
    border.color: checked ? "#F0F0F0" : "#2EFFFFFF"

    Rectangle {
        width: 16
        height: 16
        radius: 8
        y: 3
        x: root.checked ? root.width - 19 : 3
        color: root.checked ? "#181818" : "#B8B8B8"
        Behavior on x { NumberAnimation { duration: 120 } }
    }

    MouseArea {
        anchors.fill: parent
        enabled: root.enabled
        hoverEnabled: true
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: root.clicked()
    }
}
