import QtQuick

Item {
    id: root

    property string title: ""
    property string description: ""
    property bool last: false
    default property alias control: controlHost.data

    width: parent ? parent.width : 0
    height: Math.max(controlHost.childrenRect.height, textColumn.implicitHeight) + 28

    Item {
        id: textColumn
        x: 20
        y: 14
        width: Math.max(0, root.width - controlHost.width - 56)
        implicitHeight: textStack.implicitHeight
        height: implicitHeight

        Column {
            id: textStack
            width: parent.width
            spacing: 3

            Text {
                width: parent.width
                text: root.title
                color: "#F0F0F0"
                font.pixelSize: 13
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }

            Text {
                width: parent.width
                visible: root.description.length > 0
                text: root.description
                color: "#989898"
                font.pixelSize: 11
                wrapMode: Text.Wrap
            }
        }
    }

    Item {
        id: controlHost
        anchors.right: parent.right
        anchors.rightMargin: 20
        y: Math.max(14, (root.height - childrenRect.height) / 2)
        width: childrenRect.width
        height: childrenRect.height
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: "#12FFFFFF"
        visible: !root.last
    }
}
