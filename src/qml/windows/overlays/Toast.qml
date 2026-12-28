import QtQuick
import DNote.Ui 1.0

Rectangle {
    id: root
    objectName: "toastRoot"
    width: 330
    height: 50
    radius: 12
    color: "#EC202020"
    antialiasing: true

    Text {
        id: messageLabel
        objectName: "toastMessageLabel"
        anchors.left: parent.left
        anchors.leftMargin: 18
        anchors.right: undoButton.visible ? undoButton.left : parent.right
        anchors.rightMargin: undoButton.visible ? 10 : 16
        anchors.verticalCenter: parent.verticalCenter
        text: toastModel.message
        color: "#FFFFFF"
        font.family: Theme.uiFont
        font.pixelSize: 12
        elide: Text.ElideRight
    }

    Item {
        id: undoButton
        objectName: "toastUndoButton"
        visible: toastModel.undoVisible
        width: visible ? undoLabel.implicitWidth + 12 : 0
        anchors.right: parent.right
        anchors.rightMargin: 16
        anchors.verticalCenter: parent.verticalCenter
        height: 34
        property string text: toastModel.undoText

        Text {
            id: undoLabel
            anchors.centerIn: parent
            text: toastModel.undoText
            color: undoArea.containsMouse ? "#9CC3FF" : "#6EA8FF"
            font.family: Theme.uiFont
            font.pixelSize: 12
        }

        MouseArea {
            id: undoArea
            objectName: "toastUndoArea"
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: toastModel.triggerUndo()
        }
    }
}
