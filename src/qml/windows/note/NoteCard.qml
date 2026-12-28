import QtQuick

Item {
    id: root
    objectName: "noteCard"

    property real radius: 16
    property color paperColor: "#FFF3C4"
    property real cardOpacity: 1.0
    property bool active: false
    property color borderColor: "#1A000000"

    Repeater {
        model: 10

        delegate: Rectangle {
            readonly property int layerDepth: 10 - index
            x: -layerDepth
            y: -layerDepth + 3
            width: root.width + layerDepth * 2
            height: root.height + layerDepth * 2
            radius: root.radius + layerDepth
            antialiasing: true
            color: Qt.rgba(0, 0, 0, root.active ? 0.022 : 0.014)
        }
    }

    Rectangle {
        id: background
        objectName: "noteCardBackground"
        anchors.fill: parent
        radius: root.radius
        antialiasing: true
        color: Qt.rgba(root.paperColor.r, root.paperColor.g, root.paperColor.b,
                       root.cardOpacity)
        border.width: root.active ? 1.5 : 1.0
        border.color: root.borderColor
    }
}
