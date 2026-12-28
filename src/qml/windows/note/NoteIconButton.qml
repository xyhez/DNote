import QtQuick

Item {
    id: root

    property string iconName: ""
    property string toolTip: ""
    property color iconColor: "#2B2B2B"
    property bool checkable: false
    property bool checked: false
    property bool tooltipAbove: false
    property int iconSize: 18
    property int buttonSize: 28

    signal clicked()

    width: buttonSize
    height: buttonSize
    opacity: enabled ? (area.pressed ? 0.72 : 1.0) : 0.35

    Rectangle {
        id: background
        anchors.fill: parent
        radius: 6
        antialiasing: true
        color: root.checked
               ? Qt.rgba(root.iconColor.r, root.iconColor.g, root.iconColor.b, 0.18)
               : (area.containsMouse
                  ? Qt.rgba(root.iconColor.r, root.iconColor.g, root.iconColor.b, 0.08)
                  : "transparent")
    }

    NoteIcon {
        anchors.centerIn: parent
        iconName: root.iconName
        color: root.iconColor
        size: root.iconSize
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }

    NoteToolTip {
        id: toolTipItem
        anchors.fill: parent
        text: root.toolTip
        hovered: area.containsMouse
        above: root.tooltipAbove
    }

    z: toolTipItem.shown ? 100 : 0
}
