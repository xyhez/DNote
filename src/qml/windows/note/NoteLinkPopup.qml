import QtQuick
import DNote.Ui 1.0

Item {
    id: root
    objectName: "noteLinkPopup"

    property var editor: null
    property var hostWindow: null
    property bool shown: false

    visible: shown
    z: 270
    width: 348
    height: contentColumn.implicitHeight + 24

    signal closeRequested()

    function showFor(sourceEditor) {
        var currentEditor = sourceEditor || root.editor
        var selection = ""
        if (currentEditor && currentEditor.selectedText !== undefined)
            selection = String(currentEditor.selectedText)
        urlInput.text = ""
        labelInput.text = selection
        errorLabel.text = ""
        root.shown = true
        Qt.callLater(function() {
            if (!root.shown)
                return
            urlInput.forceActiveFocus()
            urlInput.selectAll()
        })
    }

    function normalizeUrl(value) {
        if (root.hostWindow && root.hostWindow.normalizeLinkUrl)
            return root.hostWindow.normalizeLinkUrl(value)
        return ""
    }

    function confirm() {
        if (!root.editor) {
            root.dismiss()
            return
        }
        var normalized = root.normalizeUrl(urlInput.text)
        if (normalized.length === 0) {
            errorLabel.text = qsTr("请输入有效的 http/https/mailto 链接")
            urlInput.forceActiveFocus()
            return
        }
        var label = labelInput.text.trim()
        root.shown = false
        root.editor.insertLinkWithUrl(normalized, label)
        if (root.hostWindow)
            root.hostWindow.focusEditor()
    }

    function cancel() {
        root.shown = false
        errorLabel.text = ""
        if (root.hostWindow)
            root.hostWindow.focusEditor()
    }

    function dismiss() {
        root.shown = false
        errorLabel.text = ""
    }

    Rectangle {
        anchors.fill: parent
        radius: 10
        color: Theme.paper
        border.color: Theme.recallBorder
        border.width: 1
        antialiasing: true

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            preventStealing: true
            onPressed: (mouse) => mouse.accepted = true
        }
    }

    Column {
        id: contentColumn
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 12
        spacing: 7

        Text {
            text: qsTr("插入链接")
            color: Theme.recallInk
            font.family: Theme.uiFont
            font.pixelSize: 12
            font.weight: Font.DemiBold
        }

        Text {
            text: qsTr("链接地址")
            color: Theme.recallSubInk
            font.family: Theme.uiFont
            font.pixelSize: 10
        }

        Rectangle {
            width: contentColumn.width
            height: 28
            radius: 6
            color: Theme.panel
            border.color: urlInput.activeFocus ? Theme.accent : Theme.inputBorder
            border.width: 1

            TextInput {
                id: urlInput
                objectName: "noteLinkUrlInput"
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                verticalAlignment: TextInput.AlignVCenter
                color: Theme.recallInk
                selectionColor: Theme.accent
                selectedTextColor: "#FFFFFF"
                font.family: Theme.uiFont
                font.pixelSize: 11
                clip: true
                selectByMouse: true

                onTextEdited: errorLabel.text = ""
                Keys.onReturnPressed: (event) => {
                    root.confirm()
                    event.accepted = true
                }
                Keys.onEnterPressed: (event) => {
                    root.confirm()
                    event.accepted = true
                }
                Keys.onEscapePressed: (event) => {
                    root.closeRequested()
                    event.accepted = true
                }
            }
        }

        Text {
            text: qsTr("显示文本（可选，默认使用选区或链接地址）")
            color: Theme.recallSubInk
            font.family: Theme.uiFont
            font.pixelSize: 10
        }

        Rectangle {
            width: contentColumn.width
            height: 28
            radius: 6
            color: Theme.panel
            border.color: labelInput.activeFocus ? Theme.accent : Theme.inputBorder
            border.width: 1

            TextInput {
                id: labelInput
                objectName: "noteLinkLabelInput"
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                verticalAlignment: TextInput.AlignVCenter
                color: Theme.recallInk
                selectionColor: Theme.accent
                selectedTextColor: "#FFFFFF"
                font.family: Theme.uiFont
                font.pixelSize: 11
                clip: true
                selectByMouse: true

                Keys.onReturnPressed: (event) => {
                    root.confirm()
                    event.accepted = true
                }
                Keys.onEnterPressed: (event) => {
                    root.confirm()
                    event.accepted = true
                }
                Keys.onEscapePressed: (event) => {
                    root.closeRequested()
                    event.accepted = true
                }
            }
        }

        Text {
            id: errorLabel
            objectName: "noteLinkError"
            visible: text.length > 0
            width: contentColumn.width
            text: ""
            color: "#C43B3B"
            font.family: Theme.uiFont
            font.pixelSize: 10
            wrapMode: Text.Wrap
        }

        Row {
            anchors.right: parent.right
            spacing: 6

            Rectangle {
                objectName: "noteLinkCancelButton"
                width: 56
                height: 26
                radius: 6
                color: cancelArea.containsMouse ? "#0D000000" : "transparent"
                border.color: Theme.inputBorder
                border.width: 1

                Text {
                    anchors.centerIn: parent
                    text: qsTr("取消")
                    color: Theme.recallSubInk
                    font.family: Theme.uiFont
                    font.pixelSize: 11
                }

                MouseArea {
                    id: cancelArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.closeRequested()
                }
            }

            Rectangle {
                objectName: "noteLinkConfirmButton"
                width: 56
                height: 26
                radius: 6
                color: confirmArea.containsMouse ? Theme.actionGreenHover
                                                 : Theme.actionGreen

                Text {
                    anchors.centerIn: parent
                    text: qsTr("插入")
                    color: "#FFFFFF"
                    font.family: Theme.uiFont
                    font.pixelSize: 11
                }

                MouseArea {
                    id: confirmArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.confirm()
                }
            }
        }
    }
}
