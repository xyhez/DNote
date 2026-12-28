import QtQuick
import DNote.Ui 1.0

Item {
    id: root
    objectName: "dockContextMenu"
    width: 132
    height: 108

    component MenuItem: Rectangle {
        id: menuItem
        property string text
        property int action
        property color textColor: "#292d36"
        property bool destructive: false
        height: 30
        radius: 7
        color: menuArea.containsMouse
            ? (destructive ? "#1FB3261E" : "#14000000")
            : "transparent"

        Text {
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            text: menuItem.text
            textFormat: Text.PlainText
            color: menuItem.textColor
            font.family: Theme.uiFont
            font.pixelSize: 12
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }

        MouseArea {
            id: menuArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: dockRailModel.menuAction(menuItem.action)
        }
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: 1
        radius: 10
        antialiasing: true
        color: "#F7FFFFFF"
        border.color: "#1F292D36"
        border.width: 1
    }

    Column {
        anchors.fill: parent
        anchors.margins: 6
        spacing: 0

        MenuItem {
            objectName: "dockMenuExpand"
            width: parent.width
            text: qsTr("展开便签")
            action: 0
        }

        MenuItem {
            objectName: "dockMenuStore"
            width: parent.width
            text: qsTr("入库")
            action: 1
        }

        Rectangle {
            width: parent.width
            height: 1
            color: "#17000000"
        }

        MenuItem {
            objectName: "dockMenuDelete"
            width: parent.width
            text: qsTr("永久删除")
            action: 2
            destructive: true
            textColor: "#B3261E"
        }
    }
}
