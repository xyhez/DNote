import QtQuick
import DNote.Ui 1.0

Item {
    id: root
    width: 460
    height: 420
    objectName: "newNoteLocationDialog"
    focus: true

    function focusInput() {
        locationInput.forceActiveFocus()
        locationInput.cursorPosition = locationInput.text.length
    }

    Keys.onPressed: (event) => {
        if (newNoteLocationModel.promptVisible) {
            if (event.key === Qt.Key_Escape) {
                newNoteLocationModel.dismissPrompt()
            } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                if (newNoteLocationModel.promptKind === "warning")
                    newNoteLocationModel.dismissWarning()
                else if (newNoteLocationModel.promptKind === "question")
                    newNoteLocationModel.confirmMissing(false)
            }
            event.accepted = true
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            newNoteLocationModel.submit()
            event.accepted = true
        } else if (event.key === Qt.Key_Escape) {
            newNoteLocationModel.cancel()
            event.accepted = true
        }
    }

    GlassCard {
        anchors.fill: parent
        radius: 10
        paper: "#FAFAF9"
        borderColor: Theme.cardBorder
        shadowOpacity: 0.35
        shadowBlur: 0.72
        shadowVerticalOffset: 4
        contentMargin: 0

        Item {
            anchors.fill: parent
            anchors.leftMargin: 22
            anchors.rightMargin: 22
            anchors.topMargin: 20
            anchors.bottomMargin: 18

            Text {
                id: titleLabel
                objectName: "newNoteLocationTitle"
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                text: qsTr("选择便签位置")
                color: "#1F1F1F"
                font.pixelSize: 18
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }

            Text {
                id: subtitleLabel
                objectName: "newNoteLocationSubtitle"
                anchors.top: titleLabel.bottom
                anchors.topMargin: 6
                anchors.left: parent.left
                anchors.right: parent.right
                text: qsTr("输入或选择便签所属的 location，留空将放入未分类。")
                color: "#7A7A7A"
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }

            Rectangle {
                id: inputBox
                objectName: "locationPathInputBox"
                anchors.top: subtitleLabel.bottom
                anchors.topMargin: 10
                anchors.left: parent.left
                anchors.right: parent.right
                height: 34
                radius: 6
                color: "#FFFFFF"
                border.color: locationInput.activeFocus ? "#2F6FEB" : "#29000000"
                border.width: 1

                TextInput {
                    id: locationInput
                    objectName: "locationPathInput"
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    verticalAlignment: TextInput.AlignVCenter
                    color: "#2B2B2B"
                    font.pixelSize: 13
                    selectByMouse: true
                    clip: true
                    enabled: !newNoteLocationModel.promptVisible
                    text: newNoteLocationModel.inputText
                    onTextEdited: newNoteLocationModel.setInputText(text)
                    onAccepted: newNoteLocationModel.submit()
                    Keys.onPressed: (event) => {
                        if (event.key === Qt.Key_Tab && event.modifiers === Qt.NoModifier) {
                            newNoteLocationModel.completeInput()
                            event.accepted = true
                        } else if (event.key === Qt.Key_Escape) {
                            if (newNoteLocationModel.promptVisible)
                                newNoteLocationModel.dismissPrompt()
                            else
                                newNoteLocationModel.cancel()
                            event.accepted = true
                        }
                    }
                }

                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 10
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    visible: locationInput.text.length === 0
                    text: qsTr("例如 /英语 或 /C++/C++11新特性")
                    color: "#8A8A8A"
                    font.pixelSize: 13
                    elide: Text.ElideRight
                }
            }

            ListView {
                id: suggestionsList
                objectName: "locationSuggestionsList"
                anchors.top: inputBox.bottom
                anchors.topMargin: 10
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: hintLabel.top
                anchors.bottomMargin: 8
                clip: true
                spacing: 2
                model: newNoteLocationModel.suggestionItems
                boundsBehavior: Flickable.StopAtBounds
                enabled: !newNoteLocationModel.promptVisible

                delegate: Rectangle {
                    id: suggestionRow
                    width: suggestionsList.width
                    height: 30
                    radius: 5
                    color: suggestionArea.containsMouse ? "#1A2F6FEB" : "transparent"
                    property string location: modelData.location || ""
                    property string label: modelData.label || ""

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 8
                        anchors.right: parent.right
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: suggestionRow.label
                        color: suggestionArea.containsMouse ? "#2F6FEB" : "#2B2B2B"
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }

                    MouseArea {
                        id: suggestionArea
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: !newNoteLocationModel.promptVisible
                        cursorShape: Qt.PointingHandCursor
                        onClicked: newNoteLocationModel.chooseSuggestion(index)
                    }
                }
            }

            Text {
                id: hintLabel
                objectName: "newNoteLocationHint"
                anchors.bottom: buttonRow.top
                anchors.bottomMargin: 8
                anchors.left: parent.left
                anchors.right: parent.right
                text: qsTr("按 Tab 可补全已有路径，点击列表项可选择位置。")
                color: "#8A8A8A"
                font.pixelSize: 11
                elide: Text.ElideRight
            }

            Row {
                id: buttonRow
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                spacing: 8

                Rectangle {
                    id: cancelButton
                    objectName: "locationCancelButton"
                    enabled: !newNoteLocationModel.promptVisible
                    opacity: enabled ? 1.0 : 0.55
                    width: 64
                    height: 32
                    radius: 6
                    color: cancelArea.containsMouse ? "#0A000000" : "#FFFFFF"
                    border.color: "#29000000"
                    border.width: 1
                    Text {
                        anchors.centerIn: parent
                        text: qsTr("取消")
                        color: "#2B2B2B"
                        font.pixelSize: 13
                    }
                    MouseArea {
                        id: cancelArea
                        anchors.fill: parent
                        enabled: cancelButton.enabled
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: newNoteLocationModel.cancel()
                    }
                }

                Rectangle {
                    id: confirmButton
                    objectName: "locationConfirmButton"
                    enabled: !newNoteLocationModel.promptVisible
                    opacity: enabled ? 1.0 : 0.55
                    width: 64
                    height: 32
                    radius: 6
                    color: confirmArea.containsMouse ? "#245FD1" : "#2F6FEB"
                    Text {
                        anchors.centerIn: parent
                        text: qsTr("确定")
                        color: "#FFFFFF"
                        font.pixelSize: 13
                    }
                    MouseArea {
                        id: confirmArea
                        anchors.fill: parent
                        enabled: confirmButton.enabled
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: newNoteLocationModel.submit()
                    }
                }
            }
        }
    }

    Item {
        id: promptOverlay
        objectName: "newNoteLocationPrompt"
        anchors.fill: parent
        visible: newNoteLocationModel.promptVisible
        focus: visible
        z: 10

        onVisibleChanged: {
            if (visible) {
                forceActiveFocus()
            } else {
                Qt.callLater(root.focusInput)
            }
        }

        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Escape) {
                newNoteLocationModel.dismissPrompt()
            } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                if (newNoteLocationModel.promptKind === "warning")
                    newNoteLocationModel.dismissWarning()
                else if (newNoteLocationModel.promptKind === "question")
                    newNoteLocationModel.confirmMissing(false)
            } else if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) {
                // Swallow focus traversal while the prompt is modal.
            }
            event.accepted = true
        }

        MouseArea {
            objectName: "newNoteLocationPromptBlocker"
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            hoverEnabled: true
            preventStealing: true
            onPressed: (mouse) => {
                mouse.accepted = true
            }
            onClicked: (mouse) => {
                mouse.accepted = true
            }
            onDoubleClicked: (mouse) => {
                mouse.accepted = true
            }
            onWheel: (wheel) => {
                wheel.accepted = true
            }
        }

        Rectangle {
            anchors.fill: parent
            radius: 10
            color: "#66000000"
        }

        GlassCard {
            anchors.centerIn: parent
            width: 340
            height: 184
            radius: 10
            paper: "#FAFAF9"
            borderColor: Theme.cardBorder
            shadowOpacity: 0.45
            shadowBlur: 0.8
            shadowVerticalOffset: 4
            contentMargin: 0

            Item {
                anchors.fill: parent
                anchors.leftMargin: 22
                anchors.rightMargin: 22
                anchors.topMargin: 20
                anchors.bottomMargin: 18

                Text {
                    id: promptTitleLabel
                    objectName: "newNoteLocationPromptTitle"
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.right: parent.right
                    text: newNoteLocationModel.promptTitle
                    color: "#1F1F1F"
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }

                Text {
                    id: promptMessageLabel
                    objectName: "newNoteLocationPromptMessage"
                    anchors.top: promptTitleLabel.bottom
                    anchors.topMargin: 10
                    anchors.left: parent.left
                    anchors.right: parent.right
                    text: newNoteLocationModel.promptMessage
                    color: "#4A4A4A"
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                }

                Row {
                    anchors.bottom: parent.bottom
                    anchors.right: parent.right
                    spacing: 8

                    Rectangle {
                        objectName: "newNoteLocationPromptNoButton"
                        visible: newNoteLocationModel.promptKind === "question"
                        width: 64
                        height: 32
                        radius: 6
                        color: promptNoArea.containsMouse ? "#0A000000" : "#FFFFFF"
                        border.color: "#29000000"
                        border.width: 1
                        Text {
                            anchors.centerIn: parent
                            text: qsTr("否")
                            color: "#2B2B2B"
                            font.pixelSize: 13
                        }
                        MouseArea {
                            id: promptNoArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: newNoteLocationModel.confirmMissing(false)
                        }
                    }

                    Rectangle {
                        objectName: "newNoteLocationPromptYesButton"
                        visible: newNoteLocationModel.promptKind === "question"
                        width: 64
                        height: 32
                        radius: 6
                        color: promptYesArea.containsMouse ? "#245FD1" : "#2F6FEB"
                        Text {
                            anchors.centerIn: parent
                            text: qsTr("是")
                            color: "#FFFFFF"
                            font.pixelSize: 13
                        }
                        MouseArea {
                            id: promptYesArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: newNoteLocationModel.confirmMissing(true)
                        }
                    }

                    Rectangle {
                        objectName: "newNoteLocationPromptOkButton"
                        visible: newNoteLocationModel.promptKind === "warning"
                        width: 64
                        height: 32
                        radius: 6
                        color: promptOkArea.containsMouse ? "#245FD1" : "#2F6FEB"
                        Text {
                            anchors.centerIn: parent
                            text: qsTr("确定")
                            color: "#FFFFFF"
                            font.pixelSize: 13
                        }
                        MouseArea {
                            id: promptOkArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: newNoteLocationModel.dismissWarning()
                        }
                    }
                }
            }
        }
    }
}
