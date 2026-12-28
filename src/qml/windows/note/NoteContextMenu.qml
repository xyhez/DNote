import QtQuick
import DNote.Ui 1.0

Item {
    id: root
    objectName: "noteContextMenu"

    property var editor: null
    property var hostWindow: null
    property bool shown: false
    readonly property bool readOnlyMode: root.editor !== null
                                         && root.editor.readOnly === true
    property real requestedX: 0
    property real requestedY: 0

    visible: shown
    z: 290
    width: 204
    height: mainColumn.implicitHeight + 16

    function showAt(localPosition, sourceItem) {
        if (!sourceItem || !root.hostWindow)
            return
        var mapped = sourceItem.mapToItem(root.hostWindow, localPosition)
        root.requestedX = mapped.x
        root.requestedY = mapped.y
        root.shown = true
        root.updateClamp()
        Qt.callLater(function() {
            if (root.shown)
                root.updateClamp()
        })
    }

    function hideMenu() {
        root.shown = false
    }

    function updateClamp() {
        if (!root.hostWindow)
            return
        var margin = (root.hostWindow.shadowMarginValue !== undefined
                      ? root.hostWindow.shadowMarginValue : 14) + 6
        var maxX = Math.max(margin, root.hostWindow.width - margin - root.width)
        var maxY = Math.max(margin, root.hostWindow.height - margin - root.height)
        root.x = Math.max(margin, Math.min(maxX, root.requestedX))
        root.y = Math.max(margin, Math.min(maxY, root.requestedY))
    }

    onHeightChanged: {
        if (root.shown)
            root.updateClamp()
    }

    Rectangle {
        anchors.fill: parent
        radius: 9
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
        id: mainColumn
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 8
        spacing: 2

        Rectangle {
            objectName: "noteContextCopyButton"
            width: mainColumn.width
            height: 28
            radius: 5
            color: copyArea.containsMouse ? "#0D000000" : "transparent"

            Text {
                anchors.left: parent.left
                anchors.leftMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("复制")
                color: Theme.recallInk
                font.family: Theme.uiFont
                font.pixelSize: 11
            }

            MouseArea {
                id: copyArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    if (root.editor)
                        root.editor.copy()
                    root.hideMenu()
                }
            }
        }

        Rectangle {
            objectName: "noteContextCutButton"
            visible: !root.readOnlyMode
            width: mainColumn.width
            height: 28
            radius: 5
            color: cutArea.containsMouse ? "#0D000000" : "transparent"

            Text {
                anchors.left: parent.left
                anchors.leftMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("剪切")
                color: Theme.recallInk
                font.family: Theme.uiFont
                font.pixelSize: 11
            }

            MouseArea {
                id: cutArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    if (root.editor)
                        root.editor.cut()
                    root.hideMenu()
                }
            }
        }

        Rectangle {
            objectName: "noteContextPasteButton"
            visible: !root.readOnlyMode
            width: mainColumn.width
            height: 28
            radius: 5
            color: pasteArea.containsMouse ? "#0D000000" : "transparent"

            Text {
                anchors.left: parent.left
                anchors.leftMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("粘贴")
                color: Theme.recallInk
                font.family: Theme.uiFont
                font.pixelSize: 11
            }

            MouseArea {
                id: pasteArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    if (root.editor)
                        root.editor.paste()
                    root.hideMenu()
                }
            }
        }

        Rectangle {
            objectName: "noteContextSelectAllButton"
            width: mainColumn.width
            height: 28
            radius: 5
            color: selectAllArea.containsMouse ? "#0D000000" : "transparent"

            Text {
                anchors.left: parent.left
                anchors.leftMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("全选")
                color: Theme.recallInk
                font.family: Theme.uiFont
                font.pixelSize: 11
            }

            MouseArea {
                id: selectAllArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    if (root.editor)
                        root.editor.selectAll()
                    root.hideMenu()
                }
            }
        }

        Rectangle {
            width: mainColumn.width
            height: 1
            color: Theme.hairline
        }

        Item {
            id: imageSection
            objectName: "noteContextImageSection"
            visible: root.editor !== null && root.editor.hasSelectedImage === true
                     && root.editor.readOnly === false
            width: mainColumn.width
            height: visible ? imageColumn.implicitHeight : 0

            Column {
                id: imageColumn
                visible: imageSection.visible
                width: parent.width
                spacing: 2

                Text {
                    width: parent.width
                    height: 20
                    text: qsTr("图片宽度")
                    color: Theme.recallSubInk
                    font.family: Theme.uiFont
                    font.pixelSize: 10
                    verticalAlignment: Text.AlignVCenter
                }

                Row {
                    spacing: 4

                    Repeater {
                        model: [
                            { percent: 25, label: "25%" },
                            { percent: 50, label: "50%" },
                            { percent: 75, label: "75%" },
                            { percent: 100, label: "100%" }
                        ]

                        Rectangle {
                            objectName: "noteContextImageWidth" + modelData.percent
                            property int widthPercent: modelData.percent
                            visible: imageSection.visible
                            width: (imageColumn.width - 12) / 4
                            height: 24
                            radius: 5
                            color: widthArea.containsMouse ? "#0D000000" : "transparent"
                            border.color: Theme.inputBorder
                            border.width: 1

                            Text {
                                anchors.centerIn: parent
                                text: modelData.label
                                color: Theme.recallInk
                                font.family: Theme.uiFont
                                font.pixelSize: 10
                            }

                            MouseArea {
                                id: widthArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (root.editor)
                                        root.editor.setSelectedImageWidth(widthPercent)
                                    root.hideMenu()
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    objectName: "noteContextImageReplaceButton"
                    visible: imageSection.visible
                    width: imageColumn.width
                    height: 28
                    radius: 5
                    color: replaceArea.containsMouse ? "#0D000000" : "transparent"

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("替换图片")
                        color: Theme.recallInk
                        font.family: Theme.uiFont
                        font.pixelSize: 11
                    }

                    MouseArea {
                        id: replaceArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            root.hideMenu()
                            if (root.editor)
                                root.editor.requestImageReplace()
                        }
                    }
                }

                Rectangle {
                    objectName: "noteContextImageRemoveButton"
                    visible: imageSection.visible
                    width: imageColumn.width
                    height: 28
                    radius: 5
                    color: removeArea.containsMouse ? "#0D000000" : "transparent"

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("删除图片")
                        color: "#A3273A"
                        font.family: Theme.uiFont
                        font.pixelSize: 11
                    }

                    MouseArea {
                        id: removeArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            root.hideMenu()
                            if (root.editor)
                                root.editor.removeSelectedImage()
                        }
                    }
                }
            }
        }
    }
}
