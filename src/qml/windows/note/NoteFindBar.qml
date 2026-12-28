import QtQuick
import DNote.Ui 1.0

Rectangle {
    id: root
    objectName: "noteFindBar"

    property var editor: null
    property bool open: false

    visible: open
    z: 240
    width: 286
    height: 38
    radius: 9
    color: Theme.paper
    border.color: Theme.recallBorder
    border.width: 1
    antialiasing: true

    signal closeRequested()

    function showBar() {
        root.open = true
        Qt.callLater(function() {
            if (!root.open)
                return
            findInput.forceActiveFocus()
            findInput.selectAll()
        })
    }

    function dismiss() {
        if (root.editor && root.editor.clearFind)
            root.editor.clearFind()
        root.open = false
    }

    function resetUi() {
        root.open = false
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        preventStealing: true
        onPressed: (mouse) => mouse.accepted = true
    }

    TextInput {
        id: findInput
        objectName: "noteFindInput"
        anchors.left: parent.left
        anchors.leftMargin: 10
        anchors.right: countLabel.left
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        height: parent.height
        verticalAlignment: TextInput.AlignVCenter
        text: root.editor && root.editor.findQuery !== undefined
              ? root.editor.findQuery : ""
        color: Theme.recallInk
        selectionColor: Theme.accent
        selectedTextColor: "#FFFFFF"
        font.family: Theme.uiFont
        font.pixelSize: 11
        clip: true
        selectByMouse: true

        onTextChanged: {
            if (root.editor && root.editor.findQuery !== text)
                root.editor.findText(text)
        }

        Keys.onReturnPressed: (event) => {
            if (root.editor) {
                if (event.modifiers & Qt.ShiftModifier)
                    root.editor.findPrev()
                else
                    root.editor.findNext()
            }
            event.accepted = true
        }
        Keys.onEnterPressed: (event) => {
            if (root.editor) {
                if (event.modifiers & Qt.ShiftModifier)
                    root.editor.findPrev()
                else
                    root.editor.findNext()
            }
            event.accepted = true
        }
        Keys.onEscapePressed: (event) => {
            root.closeRequested()
            event.accepted = true
        }
    }

    Text {
        id: countLabel
        objectName: "noteFindCount"
        anchors.right: prevButton.left
        anchors.rightMargin: 6
        anchors.verticalCenter: parent.verticalCenter
        width: 42
        horizontalAlignment: Text.AlignRight
        text: root.editor && root.editor.findCountText !== undefined
              ? root.editor.findCountText : ""
        color: Theme.recallSubInk
        font.family: Theme.uiFont
        font.pixelSize: 10
        elide: Text.ElideRight
    }

    Rectangle {
        id: prevButton
        objectName: "noteFindPrevButton"
        anchors.right: nextButton.left
        anchors.rightMargin: 2
        anchors.verticalCenter: parent.verticalCenter
        width: 24
        height: 24
        radius: 5
        color: prevArea.containsMouse ? "#0D000000" : "transparent"

        Text {
            anchors.centerIn: parent
            text: "‹"
            color: Theme.recallInk
            font.family: Theme.uiFont
            font.pixelSize: 15
        }

        MouseArea {
            id: prevArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                if (root.editor)
                    root.editor.findPrev()
            }
        }
    }

    Rectangle {
        id: nextButton
        objectName: "noteFindNextButton"
        anchors.right: closeButton.left
        anchors.rightMargin: 2
        anchors.verticalCenter: parent.verticalCenter
        width: 24
        height: 24
        radius: 5
        color: nextArea.containsMouse ? "#0D000000" : "transparent"

        Text {
            anchors.centerIn: parent
            text: "›"
            color: Theme.recallInk
            font.family: Theme.uiFont
            font.pixelSize: 15
        }

        MouseArea {
            id: nextArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                if (root.editor)
                    root.editor.findNext()
            }
        }
    }

    Rectangle {
        id: closeButton
        objectName: "noteFindCloseButton"
        anchors.right: parent.right
        anchors.rightMargin: 6
        anchors.verticalCenter: parent.verticalCenter
        width: 24
        height: 24
        radius: 5
        color: closeArea.containsMouse ? "#0D000000" : "transparent"

        Text {
            anchors.centerIn: parent
            text: "×"
            color: Theme.recallSubInk
            font.family: Theme.uiFont
            font.pixelSize: 14
        }

        MouseArea {
            id: closeArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.closeRequested()
        }
    }
}
