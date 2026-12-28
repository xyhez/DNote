import QtQuick

Item {
    id: root

    property int noteColor: 0
    property color dotColor: "#FFF3C4"
    property bool selected: false
    property int dotSize: 24
    property string toolTip: ""

    signal activated()

    width: dotSize
    height: dotSize

    Rectangle {
        anchors.centerIn: parent
        width: root.selected ? root.dotSize - 2 : root.dotSize - 4
        height: width
        radius: width / 2
        antialiasing: true
        color: "transparent"
        border.width: 1
        border.color: root.selected ? "#37000000" : "#23000000"
        visible: root.selected || area.containsMouse
    }

    Rectangle {
        id: dot
        anchors.centerIn: parent
        width: root.selected ? root.dotSize - 4 : root.dotSize - 8
        height: width
        radius: width / 2
        antialiasing: true
        color: root.dotColor
        border.width: root.selected ? 2 : 1
        border.color: root.selected ? "#F2FFFFFF" : "#1E000000"
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton
        cursorShape: Qt.PointingHandCursor
        onClicked: root.activated()
    }

    NoteToolTip {
        id: toolTipItem
        anchors.fill: parent
        text: root.toolTip
        hovered: area.containsMouse
    }

    z: toolTipItem.shown ? 100 : 0
}
