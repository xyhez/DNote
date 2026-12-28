import QtQuick
import DNote.Ui 1.0

Rectangle {
    id: root
    objectName: "noteAppearancePanel"

    property var model: null
    property string customColorDraft: ""
    property string fontFamilyDraft: ""

    visible: model ? model.appearanceOpen : false
    width: 264
    height: contentColumn.implicitHeight + 24
    radius: 10
    color: Theme.paper
    border.color: Theme.recallBorder
    border.width: 1
    antialiasing: true
    z: 40

    function syncCustomColorDraft() {
        var value = model ? model.customColor : ""
        customColorDraft = value
        if (customColorEdit.text !== value)
            customColorEdit.text = value
    }

    function syncFontFamilyDraft() {
        var value = model ? model.fontFamily : ""
        fontFamilyDraft = value
        if (fontFamilyEdit.text !== value)
            fontFamilyEdit.text = value
    }

    function applyCustomColor() {
        var text = customColorDraft.trim()
        if (model && text.length > 0)
            model.setCustomColor(text)
    }

    function applyFontFamily() {
        if (!model)
            return
        model.setFontFamily(fontFamilyDraft.trim())
    }

    Component.onCompleted: {
        syncCustomColorDraft()
        syncFontFamilyDraft()
    }

    Connections {
        target: root.model
        enabled: root.model !== null
        function onColorChanged() {
            root.syncCustomColorDraft()
        }
        function onFontFamilyChanged() {
            root.syncFontFamilyDraft()
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        preventStealing: true
        onPressed: (mouse) => mouse.accepted = true
    }

    Column {
        id: contentColumn
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 12
        spacing: 6

        Item {
            anchors.left: parent.left
            anchors.right: parent.right
            height: 24

            Text {
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("外观与编辑")
                color: Theme.recallInk
                font.family: Theme.uiFont
                font.pixelSize: 12
                font.weight: Font.DemiBold
            }

            Rectangle {
                objectName: "noteAppearanceCloseButton"
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                width: 34
                height: 22
                radius: 5
                color: closeArea.containsMouse ? "#12000000" : "transparent"

                Text {
                    anchors.centerIn: parent
                    text: qsTr("完成")
                    color: Theme.recallSubInk
                    font.family: Theme.uiFont
                    font.pixelSize: 11
                }

                MouseArea {
                    id: closeArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (root.model)
                            root.model.closeAppearance()
                    }
                }
            }
        }

        Row {
            spacing: 8

            Text {
                width: 44
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("透明度")
                color: Theme.recallSubInk
                font.family: Theme.uiFont
                font.pixelSize: 11
            }

            Item {
                id: opacitySlider
                objectName: "noteOpacitySlider"
                width: 116
                height: 20
                anchors.verticalCenter: parent.verticalCenter

                readonly property real ratio: root.model
                    ? Math.max(0, Math.min(1, (root.model.opacity - 0.35) / 0.65))
                    : 1
                readonly property int percent: root.model
                    ? Math.round(root.model.opacity * 100) : 100

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width
                    height: 4
                    radius: 2
                    color: "#1A000000"
                }

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width * opacitySlider.ratio
                    height: 4
                    radius: 2
                    color: Theme.actionGreen
                }

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    x: Math.max(0, Math.min(parent.width - width,
                                            parent.width * opacitySlider.ratio - width / 2))
                    width: 12
                    height: 12
                    radius: 6
                    color: Theme.panel
                    border.color: Theme.inputBorder
                    border.width: 1
                }

                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor

                    function applyAt(x) {
                        var ratio = Math.max(0, Math.min(1, x / width))
                        if (root.model)
                            root.model.setOpacity(0.35 + ratio * 0.65)
                    }

                    onPressed: (mouse) => applyAt(mouse.x)
                    onPositionChanged: (mouse) => {
                        if (pressed)
                            applyAt(mouse.x)
                    }
                    onReleased: {
                        if (root.model)
                            root.model.saveNow()
                    }
                }
            }

            Text {
                objectName: "noteOpacityValue"
                width: 34
                anchors.verticalCenter: parent.verticalCenter
                horizontalAlignment: Text.AlignRight
                text: opacitySlider.percent + "%"
                color: Theme.recallInk
                font.family: Theme.uiFont
                font.pixelSize: 11
            }
        }

        Row {
            spacing: 8

            Text {
                width: 44
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("字号")
                color: Theme.recallSubInk
                font.family: Theme.uiFont
                font.pixelSize: 11
            }

            Row {
                spacing: 2
                anchors.verticalCenter: parent.verticalCenter

                Repeater {
                    model: root.model ? root.model.fontSizePresets
                                      : [11, 12, 13, 14, 15, 16, 18]

                    Rectangle {
                        objectName: "noteFontSizeButton"
                        width: 24
                        height: 24
                        radius: 5
                        property int fontSizeValue: modelData
                        property bool selected: root.model
                            ? root.model.fontPointSize === modelData : false
                        color: selected
                               ? Qt.rgba(Theme.actionGreen.r, Theme.actionGreen.g,
                                         Theme.actionGreen.b, 0.15)
                               : (fontArea.containsMouse ? "#0D000000" : "transparent")
                        border.width: selected ? 1 : 0
                        border.color: Theme.inputBorder
                        antialiasing: true

                        Text {
                            anchors.centerIn: parent
                            text: modelData
                            color: parent.selected ? Theme.recallInk : Theme.recallSubInk
                            font.family: Theme.uiFont
                            font.pixelSize: 10
                        }

                        MouseArea {
                            id: fontArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (root.model)
                                    root.model.setFontPointSize(modelData)
                            }
                        }
                    }
                }
            }
        }

        Row {
            spacing: 6

            Text {
                width: 44
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("自定义色")
                color: Theme.recallSubInk
                font.family: Theme.uiFont
                font.pixelSize: 11
            }

            Rectangle {
                width: 86
                height: 24
                radius: 6
                color: Theme.panel
                border.color: customColorEdit.activeFocus ? Theme.accent : Theme.inputBorder
                border.width: 1

                TextInput {
                    id: customColorEdit
                    objectName: "noteCustomColorEdit"
                    anchors.fill: parent
                    anchors.leftMargin: 7
                    anchors.rightMargin: 7
                    verticalAlignment: TextInput.AlignVCenter
                    text: ""
                    color: Theme.recallInk
                    font.family: Theme.uiFont
                    font.pixelSize: 11
                    maximumLength: 7
                    selectByMouse: true
                    clip: true
                    onTextChanged: {
                        if (text !== root.customColorDraft)
                            root.customColorDraft = text
                    }
                    onAccepted: root.applyCustomColor()
                }
            }

            Rectangle {
                objectName: "noteCustomColorApplyButton"
                width: 40
                height: 24
                radius: 6
                color: applyArea.containsMouse ? Theme.actionGreenHover : Theme.actionGreen

                Text {
                    anchors.centerIn: parent
                    text: qsTr("应用")
                    color: "#FFFFFF"
                    font.family: Theme.uiFont
                    font.pixelSize: 11
                }

                MouseArea {
                    id: applyArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.applyCustomColor()
                }
            }
        }

        Rectangle {
            objectName: "noteResetColorButton"
            visible: root.model ? root.model.hasCustomColor : false
            anchors.left: parent.left
            anchors.right: parent.right
            height: visible ? 26 : 0
            radius: 6
            color: resetArea.containsMouse ? "#0D000000" : "transparent"
            border.color: Theme.inputBorder
            border.width: 1

            Text {
                anchors.centerIn: parent
                text: qsTr("恢复预设颜色")
                color: Theme.recallSubInk
                font.family: Theme.uiFont
                font.pixelSize: 11
            }

            MouseArea {
                id: resetArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    if (root.model)
                        root.model.clearCustomColor()
                }
            }
        }

        Row {
            spacing: 6

            Text {
                width: 44
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("便签字体")
                color: Theme.recallSubInk
                font.family: Theme.uiFont
                font.pixelSize: 11
            }

            Rectangle {
                width: 132
                height: 24
                radius: 6
                color: Theme.panel
                border.color: fontFamilyEdit.activeFocus ? Theme.accent : Theme.inputBorder
                border.width: 1

                TextInput {
                    id: fontFamilyEdit
                    objectName: "noteFontFamilyEdit"
                    anchors.fill: parent
                    anchors.leftMargin: 7
                    anchors.rightMargin: 7
                    verticalAlignment: TextInput.AlignVCenter
                    text: ""
                    color: Theme.recallInk
                    font.family: Theme.uiFont
                    font.pixelSize: 11
                    maximumLength: 128
                    selectByMouse: true
                    clip: true
                    onTextChanged: {
                        if (text !== root.fontFamilyDraft)
                            root.fontFamilyDraft = text
                    }
                    onAccepted: root.applyFontFamily()
                }

                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 7
                    anchors.verticalCenter: parent.verticalCenter
                    visible: fontFamilyEdit.text.length === 0
                    text: root.model && root.model.defaultFontFamily.length > 0
                          ? root.model.defaultFontFamily : qsTr("默认字体")
                    color: Theme.recallHint
                    font.family: Theme.uiFont
                    font.pixelSize: 11
                }
            }

            Rectangle {
                objectName: "noteFontFamilyApplyButton"
                width: 40
                height: 24
                radius: 6
                color: fontApplyArea.containsMouse ? Theme.actionGreenHover : Theme.actionGreen

                Text {
                    anchors.centerIn: parent
                    text: qsTr("应用")
                    color: "#FFFFFF"
                    font.family: Theme.uiFont
                    font.pixelSize: 11
                }

                MouseArea {
                    id: fontApplyArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.applyFontFamily()
                }
            }
        }

        Rectangle {
            objectName: "noteFontResetFamilyButton"
            visible: root.model ? root.model.fontFamily.length > 0 : false
            anchors.left: parent.left
            anchors.right: parent.right
            height: visible ? 26 : 0
            radius: 6
            color: fontResetArea.containsMouse ? "#0D000000" : "transparent"
            border.color: Theme.inputBorder
            border.width: 1

            Text {
                anchors.centerIn: parent
                text: qsTr("恢复默认字体")
                color: Theme.recallSubInk
                font.family: Theme.uiFont
                font.pixelSize: 11
            }

            MouseArea {
                id: fontResetArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    if (root.model)
                        root.model.setFontFamily("")
                }
            }
        }

        Rectangle {
            objectName: "noteEditToggleButton"
            anchors.left: parent.left
            anchors.right: parent.right
            height: 28
            radius: 6
            color: editArea.containsMouse ? "#0F000000" : "#08000000"
            border.color: Theme.inputBorder
            border.width: 1

            Text {
                anchors.centerIn: parent
                text: root.model && root.model.editing
                      ? qsTr("退出编辑") : qsTr("进入编辑")
                color: Theme.recallInk
                font.family: Theme.uiFont
                font.pixelSize: 11
            }

            MouseArea {
                id: editArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    if (!root.model)
                        return
                    var next = !root.model.editing
                    root.model.setEditing(next)
                    if (next)
                        root.model.closeAppearance()
                }
            }
        }
    }
}
