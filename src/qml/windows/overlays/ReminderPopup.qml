import QtQuick
import DNote.Ui 1.0

Item {
    id: root
    objectName: "reminderPopupRoot"
    width: 360
    height: 204
    focus: true

    function focusDateInput() {
        dateInput.forceActiveFocus()
    }

    component PresetButton: Rectangle {
        id: presetButton
        property string text
        property int presetIndex: 0

        height: 34
        radius: 8
        color: presetArea.containsMouse ? "#17000000" : "#0D000000"

        Text {
            anchors.fill: parent
            anchors.leftMargin: 4
            anchors.rightMargin: 4
            verticalAlignment: Text.AlignVCenter
            horizontalAlignment: Text.AlignHCenter
            text: presetButton.text
            color: Theme.recallInk
            font.family: Theme.uiFont
            font.pixelSize: 12
            elide: Text.ElideRight
        }

        MouseArea {
            id: presetArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: reminderModel.applyPreset(presetButton.presetIndex)
        }
    }

    GlassCard {
        id: card
        objectName: "reminderPopupCard"
        anchors.fill: parent
        radius: 12
        paper: Theme.paper
        borderColor: "#1E000000"
        shadowOpacity: 0.28
        shadowBlur: 0.62
        shadowVerticalOffset: 4
        contentMargin: 0

        Item {
            id: content
            anchors.fill: parent
            anchors.leftMargin: 18
            anchors.rightMargin: 18
            anchors.topMargin: 16
            anchors.bottomMargin: 16

            Row {
                id: presetRow
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: 34
                spacing: 6

                PresetButton {
                    id: preset15Button
                    objectName: "reminderPreset15Button"
                    text: qsTr("15 分钟后")
                    presetIndex: 0
                    width: (presetRow.width - closeButton.width - 18) / 3
                }

                PresetButton {
                    id: preset60Button
                    objectName: "reminderPreset60Button"
                    text: qsTr("1 小时后")
                    presetIndex: 1
                    width: (presetRow.width - closeButton.width - 18) / 3
                }

                PresetButton {
                    id: presetTomorrowButton
                    objectName: "reminderPresetTomorrowButton"
                    text: qsTr("明天 9 点")
                    presetIndex: 2
                    width: (presetRow.width - closeButton.width - 18) / 3
                }

                Item {
                    id: closeButton
                    objectName: "reminderCloseButton"
                    width: 34
                    height: 34

                    Rectangle {
                        anchors.fill: parent
                        radius: 7
                        color: closeArea.containsMouse ? "#0F000000" : "transparent"
                    }

                    Text {
                        anchors.centerIn: parent
                        text: "\u00D7"
                        color: closeArea.containsMouse ? Theme.recallInk : Theme.recallSubInk
                        font.family: Theme.uiFont
                        font.pixelSize: 20
                    }

                    MouseArea {
                        id: closeArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: reminderModel.dismiss()
                    }
                }
            }

            Row {
                id: inputRow
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: presetRow.bottom
                anchors.topMargin: 10
                height: 38
                spacing: 8

                Rectangle {
                    id: inputBox
                    width: inputRow.width - setButton.width - inputRow.spacing
                    height: 38
                    radius: 8
                    color: "#73FFFFFF"
                    border.color: "#1F000000"
                    border.width: 1

                    TextInput {
                        id: dateInput
                        objectName: "reminderDateEdit"
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        verticalAlignment: TextInput.AlignVCenter
                        color: Theme.recallInk
                        font.family: Theme.uiFont
                        font.pixelSize: 13
                        selectByMouse: true
                        clip: true
                        text: reminderModel.inputText
                        onTextEdited: reminderModel.setInputText(text)
                        onAccepted: reminderModel.confirm()
                    }
                }

                Rectangle {
                    id: setButton
                    objectName: "reminderSetButton"
                    property string text: qsTr("设置")
                    width: setLabel.implicitWidth + 32
                    height: 38
                    radius: 8
                    color: setArea.containsMouse ? "#21000000" : "#14000000"

                    Text {
                        id: setLabel
                        anchors.centerIn: parent
                        text: setButton.text
                        color: Theme.recallInk
                        font.family: Theme.uiFont
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }

                    MouseArea {
                        id: setArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: reminderModel.confirm()
                    }
                }
            }

            Item {
                id: clearButton
                objectName: "reminderClearButton"
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                width: clearLabel.implicitWidth
                height: 22
                property string text: qsTr("清除提醒")

                Text {
                    id: clearLabel
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    text: clearButton.text
                    color: clearArea.containsMouse ? Theme.recallInk : "#8A8A8A"
                    font.family: Theme.uiFont
                    font.pixelSize: 12
                }

                MouseArea {
                    id: clearArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: reminderModel.clearReminder()
                }
            }
        }
    }
}
