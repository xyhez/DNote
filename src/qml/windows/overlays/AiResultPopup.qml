import QtQuick
import DNote.Ui 1.0

Item {
    id: root
    objectName: "aiResultPopup"
    width: 720
    height: 405
    focus: true

    function cancelPointer() {
        dragArea.pointerActive = false
        dragArea.activeCursor = Qt.OpenHandCursor
    }

    MouseArea {
        id: dragArea
        objectName: "aiPopupPointerArea"
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        hoverEnabled: true
        preventStealing: true
        property real lastX: width / 2
        property real lastY: height / 2
        property bool pointerActive: false
        property int activeCursor: Qt.OpenHandCursor

        function edgesAt(x, y) {
            return aiPopupModel.edgeMaskAt(x, y)
        }

        function cursorForEdges(edges) {
            var left = (edges & 1) !== 0
            var right = (edges & 2) !== 0
            var top = (edges & 4) !== 0
            var bottom = (edges & 8) !== 0
            if ((left && top) || (right && bottom))
                return Qt.SizeFDiagCursor
            if ((right && top) || (left && bottom))
                return Qt.SizeBDiagCursor
            if (left || right)
                return Qt.SizeHorCursor
            if (top || bottom)
                return Qt.SizeVerCursor
            return Qt.OpenHandCursor
        }

        cursorShape: pointerActive ? activeCursor : cursorForEdges(edgesAt(lastX, lastY))

        onPressed: (mouse) => {
            if (mouse.button !== Qt.LeftButton)
                return
            lastX = mouse.x
            lastY = mouse.y
            pointerActive = true
            var edges = edgesAt(mouse.x, mouse.y)
            activeCursor = edges !== 0 ? cursorForEdges(edges) : Qt.ClosedHandCursor
            aiPopupModel.beginPointer(mouse.x, mouse.y)
            mouse.accepted = true
        }

        onPositionChanged: (mouse) => {
            lastX = mouse.x
            lastY = mouse.y
            if (pointerActive)
                aiPopupModel.movePointer(mouse.x, mouse.y)
        }

        onReleased: (mouse) => {
            if (pointerActive) {
                pointerActive = false
                aiPopupModel.endPointer()
            }
        }

        onCanceled: {
            if (pointerActive) {
                pointerActive = false
                aiPopupModel.endPointer()
            }
        }
    }

    GlassCard {
        id: card
        objectName: "aiPopupCard"
        anchors.fill: parent
        radius: 14
        paper: aiPopupModel.cardColor
        borderColor: aiPopupModel.borderColor
        shadowOpacity: 0.34
        shadowBlur: 0.72
        shadowVerticalOffset: 5
        contentMargin: 0

        Item {
            id: content
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            anchors.topMargin: 11
            anchors.bottomMargin: 11

            Text {
                id: titleLabel
                objectName: "aiPopupTitle"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                text: aiPopupModel.title
                color: aiPopupModel.inkColor
                font.family: Theme.uiFont
                font.pixelSize: 15
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }

            Row {
                id: buttonRow
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                spacing: 6

                Rectangle {
                    id: copyButton
                    objectName: "aiCopyButton"
                    property string text: qsTr("复制")
                    visible: aiPopupModel.copyVisible
                    width: visible ? copyLabel.implicitWidth + 32 : 0
                    height: 32
                    radius: 8
                    color: copyArea.containsMouse ? aiPopupModel.selectionColor
                                                  : aiPopupModel.topBarColor
                    border.color: aiPopupModel.separatorColor
                    border.width: 1

                    Text {
                        id: copyLabel
                        anchors.centerIn: parent
                        text: copyButton.text
                        color: aiPopupModel.inkColor
                        font.family: Theme.uiFont
                        font.pixelSize: 13
                    }

                    MouseArea {
                        id: copyArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: aiPopupModel.requestCopy()
                    }
                }

                Rectangle {
                    id: replaceButton
                    objectName: "aiReplaceButton"
                    property string text: qsTr("替换")
                    visible: aiPopupModel.replaceVisible
                    width: visible ? replaceLabel.implicitWidth + 32 : 0
                    height: 32
                    radius: 8
                    color: replaceArea.containsMouse ? aiPopupModel.selectionColor
                                                     : aiPopupModel.topBarColor
                    border.color: aiPopupModel.separatorColor
                    border.width: 1

                    Text {
                        id: replaceLabel
                        anchors.centerIn: parent
                        text: replaceButton.text
                        color: aiPopupModel.inkColor
                        font.family: Theme.uiFont
                        font.pixelSize: 13
                    }

                    MouseArea {
                        id: replaceArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: aiPopupModel.requestReplace()
                    }
                }

                Rectangle {
                    id: cancelButton
                    objectName: "aiCancelButton"
                    property string text: aiPopupModel.cancelText
                    width: cancelLabel.implicitWidth + 32
                    height: 32
                    radius: 8
                    color: cancelArea.containsMouse ? aiPopupModel.selectionColor
                                                    : aiPopupModel.topBarColor
                    border.color: aiPopupModel.separatorColor
                    border.width: 1

                    Text {
                        id: cancelLabel
                        anchors.centerIn: parent
                        text: cancelButton.text
                        color: aiPopupModel.inkColor
                        font.family: Theme.uiFont
                        font.pixelSize: 13
                    }

                    MouseArea {
                        id: cancelArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: aiPopupModel.requestCancel()
                    }
                }
            }

            Flickable {
                id: bodyFlick
                objectName: "aiPopupBody"
                property alias text: bodyText.text
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: titleLabel.bottom
                anchors.topMargin: 7
                anchors.bottom: buttonRow.top
                anchors.bottomMargin: 7
                clip: true
                contentWidth: width
                contentHeight: bodyText.paintedHeight
                boundsBehavior: Flickable.StopAtBounds

                Text {
                    id: bodyText
                    objectName: "aiPopupBodyText"
                    width: bodyFlick.width
                    text: aiPopupModel.bodyText
                    textFormat: aiPopupModel.markdownMode ? Text.MarkdownText : Text.PlainText
                    wrapMode: Text.WordWrap
                    color: aiPopupModel.inkColor
                    font.family: Theme.uiFont
                    font.pixelSize: 15
                }
            }
        }
    }

    Item {
        id: resizeGrip
        objectName: "aiResizeGrip"
        width: 18
        height: 18
        anchors.right: parent.right
        anchors.bottom: parent.bottom

        Repeater {
            model: [
                { cx: 15, cy: 15, length: 3 },
                { cx: 14, cy: 14, length: 6 },
                { cx: 13, cy: 13, length: 9 }
            ]

            Rectangle {
                width: modelData.length
                height: 1
                x: modelData.cx - width / 2
                y: modelData.cy - height / 2
                color: aiPopupModel.gripColor
                rotation: -45
            }
        }
    }
}
