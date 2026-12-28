import QtQuick
import DNote.Ui 1.0

Item {
    id: root
    objectName: "noteSlashMenu"

    property var editor: null
    property var model: null
    property bool manualMode: false
    property bool manualForced: false
    property bool checkQueued: false
    property int anchorRevision: 0

    readonly property bool open: editor !== null && editor.slashMenuVisible === true
    readonly property var titles: {
        if (!editor || editor.slashMenuTitles === undefined)
            return []
        return editor.slashMenuTitles
    }
    readonly property var hints: {
        if (!editor || editor.slashMenuHints === undefined)
            return []
        return editor.slashMenuHints
    }
    readonly property int currentRow: {
        if (!editor || editor.slashMenuCurrentRow === undefined)
            return -1
        return editor.slashMenuCurrentRow
    }
    readonly property int listHeight: Math.min(
        320, Math.max(1, root.titles && root.titles.length ? root.titles.length : 0) * 30)

    visible: open
    z: 260
    width: 286
    height: 16 + 30 + 6 + listHeight

    signal closeRequested()

    function looksAutoSlash() {
        if (!root.editor)
            return false
        if (root.editor.slashMenuFilter && root.editor.slashMenuFilter.length > 0)
            return true
        var plain = ""
        try {
            plain = root.editor.toPlainText()
        } catch (error) {
            return false
        }
        var position = root.editor.cursorPosition
        if (position <= 0 || position > plain.length)
            return false
        var before = plain.substring(0, position)
        var lineStart = Math.max(before.lastIndexOf("\n"), before.lastIndexOf("\u2029"))
        var line = before.substring(lineStart + 1)
        var space = line.lastIndexOf(" ")
        var token = line.substring(space + 1)
        return token.length >= 1 && token.length <= 13 && token.charAt(0) === "/"
    }

    function scheduleDetection() {
        if (root.checkQueued || root.manualForced)
            return
        root.checkQueued = true
        Qt.callLater(function() {
            root.checkQueued = false
            if (!root.editor || !root.open || root.manualForced)
                return
            root.manualMode = !root.looksAutoSlash()
            if (root.manualMode)
                searchInput.forceActiveFocus()
        })
    }

    function focusSearch() {
        if (!root.open)
            return
        root.manualForced = true
        root.manualMode = true
        searchInput.forceActiveFocus()
        searchInput.selectAll()
        Qt.callLater(function() {
            if (root.open) {
                searchInput.forceActiveFocus()
                searchInput.selectAll()
            }
        })
    }

    function resetUi() {
        root.manualMode = false
        root.manualForced = false
        root.checkQueued = false
    }

    function dismiss() {
        var wasOpen = root.editor !== null && root.editor.slashMenuVisible === true
        root.resetUi()
        if (wasOpen && root.editor.closeSlashMenu)
            root.editor.closeSlashMenu()
    }

    onEditorChanged: {
        root.resetUi()
        if (root.open)
            root.scheduleDetection()
    }

    onOpenChanged: {
        if (!root.open)
            root.resetUi()
        else
            root.scheduleDetection()
    }

    Connections {
        target: root.editor
        enabled: root.editor !== null
        ignoreUnknownSignals: true

        function onSlashMenuChanged() {
            root.anchorRevision++
            if (!root.editor || !root.editor.slashMenuVisible)
                root.resetUi()
            else
                root.scheduleDetection()
        }

        function onCursorPositionChanged() {
            root.anchorRevision++
        }

        function onContentYChanged() {
            root.anchorRevision++
        }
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
        id: content
        anchors.fill: parent
        anchors.margins: 8
        spacing: 6

        Rectangle {
            id: searchBox
            width: content.width
            height: 30
            radius: 6
            color: Theme.panel
            border.color: searchInput.activeFocus ? Theme.accent : Theme.inputBorder
            border.width: 1

            Text {
                id: slashPrefix
                anchors.left: parent.left
                anchors.leftMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                text: "/"
                color: Theme.recallHint
                font.family: Theme.uiFont
                font.pixelSize: 11
            }

            TextInput {
                id: searchInput
                objectName: "noteSlashSearch"
                anchors.left: slashPrefix.right
                anchors.leftMargin: 5
                anchors.right: parent.right
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                height: parent.height
                verticalAlignment: TextInput.AlignVCenter
                enabled: root.manualMode
                readOnly: !root.manualMode
                activeFocusOnTab: root.manualMode
                opacity: enabled ? 1.0 : 0.72
                text: root.editor && root.editor.slashMenuFilter !== undefined
                      ? root.editor.slashMenuFilter : ""
                color: Theme.recallInk
                selectionColor: Theme.accent
                selectedTextColor: "#FFFFFF"
                font.family: Theme.uiFont
                font.pixelSize: 11
                clip: true
                selectByMouse: true

                onTextChanged: {
                    if (root.editor && root.manualMode
                            && root.editor.slashMenuFilter !== text)
                        root.editor.setSlashSearchFilter(text)
                }

                Keys.onUpPressed: (event) => {
                    if (root.editor)
                        root.editor.moveSlashSelection(-1)
                    event.accepted = true
                }
                Keys.onDownPressed: (event) => {
                    if (root.editor)
                        root.editor.moveSlashSelection(1)
                    event.accepted = true
                }
                Keys.onReturnPressed: (event) => {
                    if (root.editor && root.editor.slashMenuCurrentRow >= 0)
                        root.editor.activateSlashRow(root.editor.slashMenuCurrentRow)
                    event.accepted = true
                }
                Keys.onEnterPressed: (event) => {
                    if (root.editor && root.editor.slashMenuCurrentRow >= 0)
                        root.editor.activateSlashRow(root.editor.slashMenuCurrentRow)
                    event.accepted = true
                }
                Keys.onEscapePressed: (event) => {
                    root.closeRequested()
                    event.accepted = true
                }
            }
        }

        Item {
            width: content.width
            height: root.listHeight

            ListView {
                id: listView
                objectName: "noteSlashList"
                anchors.fill: parent
                clip: true
                model: root.titles
                boundsBehavior: Flickable.StopAtBounds

                delegate: Rectangle {
                    objectName: "noteSlashRow"
                    property int rowIndex: index
                    readonly property bool current: root.currentRow === index
                    width: listView.width
                    height: 30
                    radius: 5
                    color: current
                           ? Qt.rgba(Theme.actionGreen.r, Theme.actionGreen.g,
                                     Theme.actionGreen.b, 0.15)
                           : (rowArea.containsMouse ? "#0D000000" : "transparent")

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 8
                        anchors.right: hintLabel.left
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData
                        color: Theme.recallInk
                        font.family: Theme.uiFont
                        font.pixelSize: 11
                        elide: Text.ElideRight
                    }

                    Text {
                        id: hintLabel
                        anchors.right: parent.right
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.hints.length > index ? root.hints[index] : ""
                        color: Theme.recallHint
                        font.family: Theme.uiFont
                        font.pixelSize: 10
                    }

                    MouseArea {
                        id: rowArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor

                        onEntered: {
                            if (!root.editor)
                                return
                            var current = root.editor.slashMenuCurrentRow
                            if (current >= 0 && current !== index)
                                root.editor.moveSlashSelection(index - current)
                        }

                        onClicked: {
                            if (root.editor)
                                root.editor.activateSlashRow(index)
                        }
                    }
                }
            }

            Text {
                visible: root.titles.length === 0
                anchors.centerIn: parent
                text: qsTr("无匹配命令")
                color: Theme.recallHint
                font.family: Theme.uiFont
                font.pixelSize: 11
            }
        }
    }
}
