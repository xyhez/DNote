import QtQuick
import QtQuick.Effects
import DNote.Ui 1.0

Item {
    id: root

    width: Theme.recallWidth
    height: Theme.recallHeight
    focus: recallModel.loading
    objectName: "recallWindowRoot"

    function focusQuestionInput() {
        questionInput.forceActiveFocus()
        questionInput.selectAll()
    }

    Keys.onEscapePressed: (event) => {
        if (recallModel.loading)
            recallModel.cancel()
        else
            recallModel.requestClose()
        event.accepted = true
    }

    GlassCard {
        id: card
        anchors.fill: parent
        anchors.margins: Theme.shadowMargin
        radius: Theme.radiusRecall
        paper: Theme.recallSurface
        borderColor: Theme.recallBorder
        shadowOpacity: 0.32
        shadowBlur: 0.72
        shadowVerticalOffset: 5
        contentMargin: 0

        Item {
            id: content
            anchors.fill: parent
            anchors.leftMargin: 24
            anchors.rightMargin: 24
            anchors.topMargin: 16
            anchors.bottomMargin: 20

            Item {
                id: header
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 42

                Text {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("回忆便签")
                    color: Theme.recallInk
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }

                Rectangle {
                    id: closeButton
                    objectName: "recallCloseButton"
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: closeLabel.implicitWidth + 16
                    height: 28
                    radius: 6
                    color: closeArea.containsMouse ? "#0D000000" : "transparent"

                    Text {
                        id: closeLabel
                        anchors.centerIn: parent
                        text: qsTr("关闭")
                        color: closeArea.containsMouse ? Theme.recallInk : Theme.recallSubInk
                        font.pixelSize: 12
                    }

                    MouseArea {
                        id: closeArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: recallModel.requestClose()
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    anchors.rightMargin: closeButton.width + 8
                    cursorShape: Qt.OpenHandCursor
                    onPressed: (mouse) => {
                        if (mouse.button === Qt.LeftButton)
                            recallModel.startWindowMove()
                    }
                }
            }

            Item {
                id: inputRow
                anchors.top: header.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                height: 36

                Rectangle {
                    id: inputBox
                    anchors.left: parent.left
                    anchors.right: askButton.left
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    height: 36
                    radius: 8
                    color: Theme.panel
                    border.color: Theme.inputBorder
                    border.width: 1
                    opacity: recallModel.loading ? 0.72 : 1.0

                    TextInput {
                        id: questionInput
                        objectName: "recallQuestionEdit"
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        verticalAlignment: TextInput.AlignVCenter
                        color: Theme.recallInk
                        font.pixelSize: 14
                        selectByMouse: true
                        maximumLength: 1000
                        clip: true
                        enabled: !recallModel.loading
                        text: recallModel.question
                        onTextEdited: recallModel.question = text
                        onAccepted: recallModel.submit()
                    }

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 12
                        anchors.right: parent.right
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        visible: questionInput.text.length === 0
                        text: qsTr("例如：还记得 12 月 21 号那篇讲 SQLite 的文章吗？")
                        color: "#9A9A9A"
                        font.pixelSize: 14
                        elide: Text.ElideRight
                    }
                }

                Rectangle {
                    id: askButton
                    objectName: "recallAskButton"
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 78
                    height: 36
                    radius: 8
                    color: !askEnabled
                           ? Theme.actionGreenDisabled
                           : (askArea.containsMouse ? Theme.actionGreenHover : Theme.actionGreen)
                    opacity: askEnabled ? 1.0 : 0.85

                    property bool askEnabled: !recallModel.loading

                    Text {
                        anchors.centerIn: parent
                        text: recallModel.loading ? qsTr("回忆中…") : qsTr("询问")
                        color: "#FFFFFF"
                        font.pixelSize: 13
                    }

                    MouseArea {
                        id: askArea
                        anchors.fill: parent
                        enabled: askButton.askEnabled
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: recallModel.submit()
                    }
                }
            }

            Text {
                id: statusLabel
                objectName: "recallStatusLabel"
                anchors.top: inputRow.bottom
                anchors.topMargin: 10
                anchors.left: parent.left
                anchors.right: parent.right
                text: recallModel.status
                color: Theme.recallHint
                font.pixelSize: 11
                wrapMode: Text.WordWrap
            }

            Flickable {
                id: answerFlick
                objectName: "recallAnswerView"
                anchors.top: statusLabel.bottom
                anchors.topMargin: 8
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: sourcesTitle.top
                anchors.bottomMargin: sourcesTitle.visible ? 10 : 0
                visible: recallModel.answerVisible
                clip: true
                contentWidth: width
                contentHeight: answerText.paintedHeight
                boundsBehavior: Flickable.StopAtBounds

                Text {
                    id: answerText
                    objectName: "recallAnswerText"
                    width: answerFlick.width
                    text: recallModel.answerMarkdown
                    textFormat: Text.MarkdownText
                    wrapMode: Text.WordWrap
                    color: Theme.recallInk
                    font.pixelSize: 14
                }
            }

            Item {
                id: sourcesTitle
                objectName: "recallSourcesTitle"
                anchors.left: parent.left
                anchors.bottom: sourcesFlick.top
                anchors.bottomMargin: visible ? 6 : 0
                visible: recallModel.hasSources
                height: visible ? sourcesTitleLabel.implicitHeight : 0
                width: sourcesTitleLabel.implicitWidth

                Text {
                    id: sourcesTitleLabel
                    anchors.left: parent.left
                    anchors.top: parent.top
                    text: qsTr("来源便签")
                    color: Theme.recallInk
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }
            }

            Flickable {
                id: sourcesFlick
                objectName: "recallSourcesScroll"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: visible ? Math.min(210, sourceColumn.implicitHeight) : 0
                visible: recallModel.hasSources
                clip: true
                contentWidth: width
                contentHeight: sourceColumn.implicitHeight
                boundsBehavior: Flickable.StopAtBounds

                Column {
                    id: sourceColumn
                    width: sourcesFlick.width
                    spacing: 8

                    Repeater {
                        model: recallModel.sources

                        Rectangle {
                            id: sourceCard
                            objectName: "recallSourceCard"
                            width: sourceColumn.width
                            height: sourceBody.implicitHeight + 20
                            radius: 8
                            color: Theme.recallCard
                            border.color: Theme.recallBorder
                            border.width: 1

                            property string noteId: modelData.noteId || ""

                            Item {
                                id: sourceBody
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 10
                                implicitHeight: sourceTexts.implicitHeight

                                Column {
                                    id: sourceTexts
                                    anchors.left: parent.left
                                    anchors.right: openSourceButton.left
                                    anchors.rightMargin: 10
                                    spacing: 3

                                    Text {
                                        objectName: "recallSourceTitle"
                                        width: sourceTexts.width
                                        text: "[" + (modelData.number || 1) + "] "
                                              + (modelData.title || "")
                                        color: Theme.recallInk
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                        wrapMode: Text.Wrap
                                        elide: Text.ElideRight
                                        maximumLineCount: 2
                                    }

                                    Text {
                                        objectName: "recallSourceMeta"
                                        width: sourceTexts.width
                                        visible: (modelData.meta || "").length > 0
                                        text: modelData.meta || ""
                                        color: Theme.recallHint
                                        font.pixelSize: 11
                                        wrapMode: Text.Wrap
                                    }

                                    Text {
                                        objectName: "recallSourceSnippet"
                                        width: sourceTexts.width
                                        visible: (modelData.snippet || "").length > 0
                                        text: modelData.snippet || ""
                                        color: "#555555"
                                        font.pixelSize: 12
                                        wrapMode: Text.Wrap
                                        maximumLineCount: 3
                                        elide: Text.ElideRight
                                    }
                                }

                                Rectangle {
                                    id: openSourceButton
                                    objectName: "recallOpenNoteButton"
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    width: openSourceLabel.implicitWidth + 20
                                    height: 28
                                    radius: 7
                                    color: openSourceArea.containsMouse ? "#0A000000" : Theme.recallSurface
                                    border.color: Theme.inputBorder
                                    border.width: 1

                                    property string noteId: sourceCard.noteId

                                    Text {
                                        id: openSourceLabel
                                        anchors.centerIn: parent
                                        text: qsTr("打开便签")
                                        color: Theme.recallInk
                                        font.pixelSize: 12
                                    }

                                    MouseArea {
                                        id: openSourceArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: recallModel.openNote(sourceCard.noteId)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
