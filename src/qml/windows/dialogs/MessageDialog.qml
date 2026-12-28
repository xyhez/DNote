import QtQuick
import DNote.Ui 1.0

Item {
    id: root
    width: 420
    height: 240
    objectName: "messageDialog"
    focus: true

    function focusInput() {
        if (dialogService.inputVisible) {
            messageInput.forceActiveFocus()
            messageInput.selectAll()
        } else {
            root.forceActiveFocus()
        }
    }

    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            if (!dialogService.inputVisible)
                dialogService.accept()
            event.accepted = true
        } else if (event.key === Qt.Key_Escape) {
            dialogService.cancel()
            event.accepted = true
        }
    }

    GlassCard {
        anchors.fill: parent
        radius: 12
        paper: Theme.recallSurface
        borderColor: Theme.recallBorder
        shadowOpacity: 0.32
        shadowBlur: 0.72
        shadowVerticalOffset: 5
        contentMargin: 0

        Item {
            anchors.fill: parent
            anchors.leftMargin: 24
            anchors.rightMargin: 24
            anchors.topMargin: 20
            anchors.bottomMargin: 18

            Text {
                id: titleLabel
                objectName: "messageDialogTitle"
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                text: dialogService.title
                color: Theme.recallInk
                font.pixelSize: 15
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }

            Text {
                id: messageLabel
                objectName: "messageDialogMessage"
                anchors.top: titleLabel.bottom
                anchors.topMargin: 10
                anchors.left: parent.left
                anchors.right: parent.right
                text: dialogService.message
                color: Theme.recallSubInk
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                maximumLineCount: 4
                elide: Text.ElideRight
            }

            Rectangle {
                id: inputBox
                objectName: "messageDialogInputBox"
                anchors.top: messageLabel.bottom
                anchors.topMargin: 12
                anchors.left: parent.left
                anchors.right: parent.right
                height: 34
                visible: dialogService.inputVisible
                radius: 7
                color: Theme.panel
                border.color: messageInput.activeFocus ? "#2F6FEB" : Theme.inputBorder
                border.width: 1

                TextInput {
                    id: messageInput
                    objectName: "messageDialogInput"
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    verticalAlignment: TextInput.AlignVCenter
                    color: Theme.recallInk
                    font.pixelSize: 13
                    selectByMouse: true
                    clip: true
                    text: dialogService.inputText
                    onTextEdited: dialogService.inputText = text
                    onAccepted: dialogService.accept()
                    Keys.onEscapePressed: (event) => {
                        dialogService.cancel()
                        event.accepted = true
                    }
                }
            }

            Row {
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                spacing: 8

                Rectangle {
                    id: rejectButton
                    objectName: "messageDialogRejectButton"
                    property string text: dialogService.rejectText
                    visible: dialogService.showReject
                    width: 76
                    height: 30
                    radius: 6
                    color: rejectArea.containsMouse ? "#0A000000" : Theme.panel
                    border.color: Theme.inputBorder
                    border.width: 1

                    Text {
                        anchors.centerIn: parent
                        text: rejectButton.text
                        color: Theme.recallInk
                        font.pixelSize: 13
                    }

                    MouseArea {
                        id: rejectArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: dialogService.cancel()
                    }
                }

                Rectangle {
                    id: acceptButton
                    objectName: "messageDialogAcceptButton"
                    property string text: dialogService.acceptText
                    width: Math.max(76, acceptLabel.implicitWidth + 24)
                    height: 30
                    radius: 6
                    color: acceptArea.containsMouse ? Theme.actionGreenHover
                                                     : Theme.actionGreen

                    Text {
                        id: acceptLabel
                        anchors.centerIn: parent
                        text: acceptButton.text
                        color: "#FFFFFF"
                        font.pixelSize: 13
                    }

                    MouseArea {
                        id: acceptArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: dialogService.accept()
                    }
                }
            }
        }
    }
}
