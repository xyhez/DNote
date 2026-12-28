import QtQuick
import DNote.Ui 1.0

Item {
    id: root
    objectName: "noteToolBar"

    property var model: null

    readonly property bool medium: width >= 460
    readonly property bool wide: width >= 524
    readonly property real panelMaxHeight: {
        if (root.parent && root.parent.height > 0)
            return Math.max(140, Math.min(340, root.y - 10))
        return 300
    }
    readonly property color ink: model ? model.inkColor : "#2B2B2B"
    readonly property color secondary: model ? model.secondaryColor : "#5A5A5A"
    readonly property color muted: model ? model.mutedColor : "#8A8A8A"
    readonly property color separator: model ? model.separatorColor : "#16000000"
    readonly property int buttonSize: 28
    readonly property int iconSize: 20

    // Action ids shared with NoteWindowViewModel::Action (legacy EditorToolBar order).
    readonly property var actionIds: ({
        InsertMenu: 0,
        Bold: 1,
        Italic: 2,
        Underline: 3,
        Strike: 4,
        BulletList: 5,
        NumberList: 6,
        Todo: 7,
        InlineCode: 8,
        CodeBlock: 9,
        Link: 10,
        Image: 11,
        Undo: 12,
        Redo: 13,
        HorizontalRule: 14,
        ClearFormat: 15
    })

    readonly property var actionEntries: [
        { action: 0, label: qsTr("插入内容…") },
        { action: 1, label: qsTr("加粗") },
        { action: 2, label: qsTr("斜体") },
        { action: 3, label: qsTr("下划线") },
        { action: 4, label: qsTr("删除线") },
        { action: 5, label: qsTr("无序列表") },
        { action: 6, label: qsTr("有序列表") },
        { action: 7, label: qsTr("待办清单") },
        { action: 8, label: qsTr("行内代码") },
        { action: 9, label: qsTr("代码块") },
        { action: 10, label: qsTr("链接") },
        { action: 11, label: qsTr("插入图片") },
        { action: 12, label: qsTr("撤销") },
        { action: 13, label: qsTr("重做") },
        { action: 14, label: qsTr("分隔线") },
        { action: 15, label: qsTr("清除格式") }
    ]

    readonly property var tableEditEntries: [
        { action: 1, label: qsTr("下方插入行") },
        { action: 2, label: qsTr("右侧插入列") },
        { action: 3, label: qsTr("切换表头") },
        { action: 4, label: qsTr("删除当前行") },
        { action: 5, label: qsTr("删除当前列") },
        { action: 6, label: qsTr("删除表格") }
    ]

    height: model ? model.toolBarHeight : 50

    function trigger(actionId) {
        if (model)
            model.triggerAction(actionId)
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 1
        color: root.separator
    }

    Row {
        id: buttonRow
        objectName: "noteToolButtonRow"
        anchors.left: parent.left
        anchors.leftMargin: 14
        anchors.verticalCenter: parent.verticalCenter
        spacing: 0

        NoteIconButton {
            objectName: "noteToolInsertButton"
            iconName: "plus"
            toolTip: qsTr("插入内容  Ctrl+/")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            tooltipAbove: true
            onClicked: root.trigger(root.actionIds.InsertMenu)
        }

        NoteIconButton {
            objectName: "noteToolBoldButton"
            iconName: "bold"
            toolTip: qsTr("加粗  Ctrl+B")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            tooltipAbove: true
            checkable: true
            checked: root.model ? root.model.formatBold : false
            onClicked: root.trigger(root.actionIds.Bold)
        }

        NoteIconButton {
            objectName: "noteToolItalicButton"
            iconName: "italic"
            toolTip: qsTr("斜体")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            tooltipAbove: true
            checkable: true
            checked: root.model ? root.model.formatItalic : false
            onClicked: root.trigger(root.actionIds.Italic)
        }

        NoteIconButton {
            objectName: "noteToolBulletListButton"
            iconName: "list"
            toolTip: qsTr("无序列表")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            tooltipAbove: true
            checkable: true
            checked: root.model ? root.model.formatBullet : false
            onClicked: root.trigger(root.actionIds.BulletList)
        }

        NoteIconButton {
            objectName: "noteToolTodoButton"
            iconName: "list-checks"
            toolTip: qsTr("待办清单  Ctrl+Shift+9")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            tooltipAbove: true
            checkable: true
            checked: root.model ? root.model.formatTodo : false
            onClicked: root.trigger(root.actionIds.Todo)
        }

        NoteIconButton {
            objectName: "noteToolUndoButton"
            visible: root.medium
            iconName: "undo-2"
            toolTip: qsTr("撤销  Ctrl+Z")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            tooltipAbove: true
            onClicked: root.trigger(root.actionIds.Undo)
        }

        NoteIconButton {
            objectName: "noteToolRedoButton"
            visible: root.medium
            iconName: "redo-2"
            toolTip: qsTr("重做  Ctrl+Y")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            tooltipAbove: true
            onClicked: root.trigger(root.actionIds.Redo)
        }

        NoteIconButton {
            objectName: "noteToolLinkButton"
            visible: root.medium
            iconName: "link-2"
            toolTip: qsTr("链接  Ctrl+K")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            tooltipAbove: true
            onClicked: root.trigger(root.actionIds.Link)
        }

        NoteIconButton {
            objectName: "noteToolImageButton"
            visible: root.medium
            iconName: "image-plus"
            toolTip: qsTr("插入图片")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            tooltipAbove: true
            onClicked: root.trigger(root.actionIds.Image)
        }

        NoteIconButton {
            objectName: "noteToolUnderlineButton"
            visible: root.wide
            iconName: "underline"
            toolTip: qsTr("下划线  Ctrl+U")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            tooltipAbove: true
            checkable: true
            checked: root.model ? root.model.formatUnderline : false
            onClicked: root.trigger(root.actionIds.Underline)
        }

        NoteIconButton {
            objectName: "noteToolStrikeButton"
            visible: root.wide
            iconName: "strikethrough"
            toolTip: qsTr("删除线")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            tooltipAbove: true
            checkable: true
            checked: root.model ? root.model.formatStrike : false
            onClicked: root.trigger(root.actionIds.Strike)
        }

        NoteIconButton {
            objectName: "noteToolInlineCodeButton"
            visible: root.wide
            iconName: "code"
            toolTip: qsTr("行内代码")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            tooltipAbove: true
            checkable: true
            checked: root.model ? root.model.formatInlineCode : false
            onClicked: root.trigger(root.actionIds.InlineCode)
        }

        NoteIconButton {
            objectName: "noteToolCodeBlockButton"
            visible: root.wide
            iconName: "code-xml"
            toolTip: qsTr("代码块")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            tooltipAbove: true
            checkable: true
            checked: root.model ? root.model.formatCode : false
            onClicked: root.trigger(root.actionIds.CodeBlock)
        }

        NoteIconButton {
            objectName: "noteToolHorizontalRuleButton"
            visible: root.wide
            iconName: "minus"
            toolTip: qsTr("分隔线")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            tooltipAbove: true
            onClicked: root.trigger(root.actionIds.HorizontalRule)
        }

        NoteIconButton {
            objectName: "noteToolClearFormatButton"
            visible: root.wide
            iconName: "eraser"
            toolTip: qsTr("清除格式")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            tooltipAbove: true
            onClicked: root.trigger(root.actionIds.ClearFormat)
        }

        NoteIconButton {
            objectName: "noteToolMoreButton"
            iconName: "ellipsis"
            toolTip: qsTr("更多格式")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            tooltipAbove: true
            checkable: true
            checked: root.model ? root.model.moreMenuOpen : false
            onClicked: {
                if (root.model)
                    root.model.toggleMoreMenu()
            }
        }
    }

    Text {
        id: saveStateLabel
        objectName: "noteToolSaveState"
        anchors.right: parent.right
        anchors.rightMargin: 14
        anchors.verticalCenter: parent.verticalCenter
        width: 46
        horizontalAlignment: Text.AlignRight
        elide: Text.ElideRight
        text: root.model ? root.model.saveState : qsTr("已保存")
        color: text === qsTr("保存失败")
               ? "#C43B3B"
               : (text === qsTr("保存中") ? "#5A5A5A" : root.muted)
        font.family: Theme.uiFont
        font.pixelSize: 11
    }

    Rectangle {
        id: morePanel
        objectName: "noteMorePanel"
        visible: root.model ? root.model.moreMenuOpen : false
        z: 50
        width: Math.min(244, Math.max(200, root.width - 16))
        height: Math.min(moreColumn.implicitHeight + 16, root.panelMaxHeight)
        anchors.right: parent.right
        anchors.rightMargin: 8
        y: -height - 4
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

        WheelHandler {
            onWheel: (event) => {
                var maxY = Math.max(0, moreFlick.contentHeight - moreFlick.height)
                var next = Math.max(0, Math.min(maxY,
                                                moreFlick.contentY
                                                - event.angleDelta.y / 2))
                moreFlick.contentY = next
                event.accepted = true
            }
        }

        Flickable {
            id: moreFlick
            objectName: "noteMoreScroll"
            anchors.fill: parent
            anchors.margins: 8
            clip: true
            contentWidth: width
            contentHeight: moreColumn.implicitHeight
            boundsBehavior: Flickable.StopAtBounds

            Column {
                id: moreColumn
                width: moreFlick.width
                spacing: 2

                Repeater {
                    model: root.actionEntries

                    Rectangle {
                        objectName: "noteMoreActionButton"
                        property int actionId: modelData.action
                        width: moreColumn.width
                        height: 26
                        radius: 5
                        color: actionArea.containsMouse ? "#0D000000" : "transparent"

                        Text {
                            anchors.left: parent.left
                            anchors.leftMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.label
                            color: Theme.recallInk
                            font.family: Theme.uiFont
                            font.pixelSize: 11
                        }

                        MouseArea {
                            id: actionArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (!root.model)
                                    return
                                if (modelData.action === 0)
                                    root.model.requestInsertMenu()
                                else
                                    root.model.triggerAction(modelData.action)
                                root.model.closeMoreMenu()
                            }
                        }
                    }
                }

                Rectangle {
                    width: parent.width
                    height: 1
                    color: Theme.recallBorder
                }

                Text {
                    text: qsTr("高亮")
                    color: Theme.recallSubInk
                    font.family: Theme.uiFont
                    font.pixelSize: 10
                }

                Row {
                    spacing: 6

                    Repeater {
                        model: root.model ? root.model.highlightColors : []

                        Rectangle {
                            objectName: "noteMoreHighlightButton"
                            property string colorValue: modelData.color
                            width: 22
                            height: 22
                            radius: 11
                            color: modelData.color
                            border.color: "#33000000"
                            border.width: 1
                            antialiasing: true

                            MouseArea {
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (root.model)
                                        root.model.requestHighlight(modelData.color)
                                }
                            }
                        }
                    }
                }

                Text {
                    text: qsTr("文字颜色")
                    color: Theme.recallSubInk
                    font.family: Theme.uiFont
                    font.pixelSize: 10
                }

                Row {
                    spacing: 6

                    Rectangle {
                        objectName: "noteMoreDefaultTextColorButton"
                        width: 34
                        height: 22
                        radius: 5
                        color: defaultInkArea.containsMouse ? "#0D000000" : "transparent"
                        border.color: Theme.inputBorder
                        border.width: 1

                        Text {
                            anchors.centerIn: parent
                            text: qsTr("默认")
                            color: Theme.recallInk
                            font.family: Theme.uiFont
                            font.pixelSize: 10
                        }

                        MouseArea {
                            id: defaultInkArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (root.model)
                                    root.model.requestTextColor(Qt.rgba(0, 0, 0, 0))
                            }
                        }
                    }

                    Repeater {
                        model: root.model ? root.model.textColorPresets : []

                        Rectangle {
                            objectName: "noteMoreTextColorButton"
                            property string colorValue: modelData.color
                            width: 22
                            height: 22
                            radius: 11
                            color: modelData.color
                            border.color: "#33000000"
                            border.width: 1
                            antialiasing: true

                            MouseArea {
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (root.model)
                                        root.model.requestTextColor(modelData.color)
                                }
                            }
                        }
                    }
                }

                Text {
                    text: qsTr("对齐")
                    color: Theme.recallSubInk
                    font.family: Theme.uiFont
                    font.pixelSize: 10
                }

                Row {
                    spacing: 4

                    Repeater {
                        model: [
                            { value: 1, label: qsTr("左对齐") },
                            { value: 4, label: qsTr("居中") },
                            { value: 2, label: qsTr("右对齐") }
                        ]

                        Rectangle {
                            objectName: "noteMoreAlignmentButton"
                            property int alignmentValue: modelData.value
                            property bool selected: root.model
                                ? (root.model.textAlignment & modelData.value)
                                  === modelData.value : false
                            width: 66
                            height: 24
                            radius: 5
                            color: selected
                                   ? Qt.rgba(Theme.actionGreen.r, Theme.actionGreen.g,
                                             Theme.actionGreen.b, 0.15)
                                   : (alignArea.containsMouse ? "#0D000000" : "transparent")

                            Text {
                                anchors.centerIn: parent
                                text: modelData.label
                                color: parent.selected ? Theme.recallInk
                                                       : Theme.recallSubInk
                                font.family: Theme.uiFont
                                font.pixelSize: 10
                            }

                            MouseArea {
                                id: alignArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (root.model)
                                        root.model.requestAlignment(modelData.value)
                                }
                            }
                        }
                    }
                }

                Text {
                    text: qsTr("表格")
                    color: Theme.recallSubInk
                    font.family: Theme.uiFont
                    font.pixelSize: 10
                }

                Rectangle {
                    objectName: "noteMoreTableInsertButton"
                    width: moreColumn.width
                    height: 26
                    radius: 5
                    color: tableInsertArea.containsMouse ? "#0D000000" : "transparent"

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("插入 3×3 表格")
                        color: Theme.recallInk
                        font.family: Theme.uiFont
                        font.pixelSize: 11
                    }

                    MouseArea {
                        id: tableInsertArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (root.model)
                                root.model.requestTableAction(0)
                        }
                    }
                }

                Repeater {
                    model: root.tableEditEntries

                    Rectangle {
                        objectName: "noteMoreTableActionButton"
                        property int tableAction: modelData.action
                        visible: root.model ? root.model.inTable : false
                        width: moreColumn.width
                        height: visible ? 26 : 0
                        radius: 5
                        color: tableActionArea.containsMouse ? "#0D000000" : "transparent"

                        Text {
                            anchors.left: parent.left
                            anchors.leftMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.label
                            color: Theme.recallInk
                            font.family: Theme.uiFont
                            font.pixelSize: 11
                        }

                        MouseArea {
                            id: tableActionArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (root.model)
                                    root.model.requestTableAction(modelData.action)
                            }
                        }
                    }
                }
            }
        }
    }
}
