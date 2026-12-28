import QtQuick
import DNote.Ui 1.0

Item {
    id: root
    objectName: "noteTopBar"

    property var model: null

    readonly property bool compact: width < 400
    readonly property int barMargin: compact ? 4 : 8
    readonly property int barRightMargin: compact ? 4 : 6
    readonly property int gripSize: compact ? 22 : 30
    readonly property int dotSize: compact ? 22 : 24
    readonly property int buttonSize: compact ? 26 : 34
    readonly property int iconSize: compact ? 18 : 22
    readonly property color ink: model ? model.inkColor : "#2B2B2B"
    readonly property color secondary: model ? model.secondaryColor : "#5A5A5A"

    height: model ? model.topBarHeight : 60

    Canvas {
        id: barBackground
        objectName: "noteTopBarBackground"
        anchors.fill: parent
        property color fillColor: root.model ? root.model.topBarFillColor : "#FFF3C4"
        property real cornerRadius: root.model ? root.model.cornerRadius : 16

        onFillColorChanged: requestPaint()
        onCornerRadiusChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()

        onPaint: {
            var ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            var r = Math.min(cornerRadius, Math.min(width, height))
            ctx.beginPath()
            ctx.moveTo(r, 0)
            ctx.lineTo(width - r, 0)
            ctx.quadraticCurveTo(width, 0, width, r)
            ctx.lineTo(width, height)
            ctx.lineTo(0, height)
            ctx.lineTo(0, r)
            ctx.quadraticCurveTo(0, 0, r, 0)
            ctx.closePath()
            ctx.fillStyle = fillColor
            ctx.fill()
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: root.model ? root.model.separatorColor : "#16000000"
    }

    MouseArea {
        id: dragArea
        objectName: "noteTopBarDragArea"
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        hoverEnabled: true
        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
        onPressed: (mouse) => {
            if (mouse.button === Qt.LeftButton && root.model)
                root.model.startWindowMove()
        }
        onReleased: {
            if (root.model)
                root.model.endWindowMove()
        }
        onCanceled: {
            if (root.model)
                root.model.endWindowMove()
        }
        onDoubleClicked: {
            if (root.model)
                root.model.setEditing(true)
        }
    }

    Item {
        id: grip
        objectName: "noteDragGrip"
        anchors.left: parent.left
        anchors.leftMargin: root.barMargin
        anchors.verticalCenter: parent.verticalCenter
        width: root.gripSize
        height: root.gripSize
        z: gripTip.shown ? 100 : 0
        property string toolTip: qsTr("拖动便签")

        Grid {
            anchors.centerIn: parent
            columns: 2
            columnSpacing: root.compact ? 4 : 5
            rowSpacing: root.compact ? 4 : 5

            Repeater {
                model: 6

                Rectangle {
                    width: root.compact ? 2.5 : 3
                    height: width
                    radius: width / 2
                    antialiasing: true
                    color: root.secondary
                }
            }
        }

        NoteToolTip {
            id: gripTip
            anchors.fill: parent
            text: grip.toolTip
            hovered: dragArea.containsMouse
                     && dragArea.mouseX >= grip.x
                     && dragArea.mouseX <= grip.x + grip.width
                     && dragArea.mouseY >= grip.y
                     && dragArea.mouseY <= grip.y + grip.height
        }
    }

    Row {
        id: colorRow
        anchors.left: grip.right
        anchors.leftMargin: root.compact ? 2 : 4
        anchors.verticalCenter: parent.verticalCenter
        spacing: 0

        Repeater {
            model: root.model ? root.model.colorPresets : []

            ColorDot {
                objectName: "noteColorDot"
                dotSize: root.dotSize
                noteColor: modelData.index
                dotColor: modelData.hex
                toolTip: modelData.name
                selected: root.model
                          ? (!root.model.hasCustomColor
                             && root.model.color === modelData.index)
                          : false
                onActivated: {
                    if (root.model)
                        root.model.selectColor(modelData.index)
                }
            }
        }
    }

    Row {
        id: actionRow
        anchors.right: parent.right
        anchors.rightMargin: root.barRightMargin
        anchors.verticalCenter: parent.verticalCenter
        spacing: 0

        NoteIconButton {
            objectName: "noteAppearanceButton"
            iconName: "palette"
            toolTip: qsTr("外观与编辑")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            checkable: true
            checked: root.model ? root.model.appearanceOpen : false
            onClicked: {
                if (root.model)
                    root.model.requestAppearance()
            }
        }

        NoteIconButton {
            objectName: "noteCopyMarkdownButton"
            iconName: "markdown"
            toolTip: qsTr("复制为 Markdown")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            onClicked: {
                if (root.model)
                    root.model.requestCopyMarkdown()
            }
        }

        NoteIconButton {
            objectName: "noteNewButton"
            iconName: "plus"
            toolTip: qsTr("新建便签")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            onClicked: {
                if (root.model)
                    root.model.requestNewNote()
            }
        }

        NoteIconButton {
            objectName: "notePinButton"
            iconName: root.model && root.model.pinned ? "pin" : "pin-off"
            toolTip: root.model && root.model.pinned
                     ? qsTr("取消置顶") : qsTr("置顶")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            checkable: true
            checked: root.model ? root.model.pinned : false
            onClicked: {
                if (root.model)
                    root.model.togglePinned()
            }
        }

        NoteIconButton {
            objectName: "noteReminderButton"
            iconName: "bell"
            toolTip: root.model && root.model.reminderActive
                     ? qsTr("修改提醒") : qsTr("设置提醒")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            checkable: true
            checked: root.model ? root.model.reminderActive : false
            onClicked: {
                if (root.model)
                    root.model.requestReminder()
            }
        }

        NoteIconButton {
            objectName: "noteStoreButton"
            iconName: "circle-check"
            toolTip: qsTr("入库")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            onClicked: {
                if (root.model)
                    root.model.requestStore()
            }
        }

        NoteIconButton {
            objectName: "noteCollapseButton"
            iconName: "chevron-down"
            toolTip: qsTr("收起")
            iconColor: root.ink
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            onClicked: {
                if (root.model)
                    root.model.requestCollapse()
            }
        }
    }
}
