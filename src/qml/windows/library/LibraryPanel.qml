import QtQuick
import DNote.Ui 1.0

Item {
    id: panel

    implicitWidth: 720
    implicitHeight: 520
    objectName: "libraryPanel"

    property bool embedded: true
    property var model: (typeof libraryModel !== "undefined" && libraryModel)
                        ? libraryModel
                        : null

    readonly property color folderPanelColor: embedded ? "#202020" : "#F5F5F4"
    readonly property color folderPanelBorder: embedded ? Qt.rgba(1, 1, 1, 0.08) : "transparent"
    readonly property color folderTextColor: embedded ? "#D8D8D8" : "#2B2B2B"
    readonly property color folderSelectedColor: embedded ? "#8FBF9F" : "#2F6FEB"
    readonly property color noteTitleColor: embedded ? "#E8E8E8" : "#2B2B2B"
    readonly property color noteMetaColor: Theme.recallHint
    readonly property color viewButtonColor: embedded ? "#8FBF9F" : "#2F6FEB"
    readonly property color deleteButtonColor: embedded ? "#B8B8B8" : Theme.recallSubInk

    Item {
        id: headerBlock
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: panel.embedded ? 24 : 54

        Text {
            id: standaloneTitle
            objectName: "libraryTitle"
            visible: !panel.embedded
            anchors.left: parent.left
            anchors.top: parent.top
            text: qsTr("便签库")
            color: "#1F1F1F"
            font.pixelSize: 24
            font.weight: Font.Bold
        }

        Text {
            id: standaloneSubtitle
            objectName: "librarySubtitle"
            visible: !panel.embedded
            anchors.left: parent.left
            anchors.top: standaloneTitle.bottom
            anchors.topMargin: 6
            text: qsTr("所有便签按文件夹整理，收起仅临时挂入胶囊方便取用。")
            color: Theme.recallHint
            font.pixelSize: 12
        }

        Text {
            id: embeddedSubtitle
            objectName: "libraryEmbeddedSubtitle"
            visible: panel.embedded
            anchors.left: parent.left
            anchors.verticalCenter: countChip.verticalCenter
            text: qsTr("所有便签按文件夹整理，支持查看与删除。")
            color: "#8A8A8A"
            font.pixelSize: 12
        }

        Rectangle {
            id: countChip
            height: 24
            width: countLabel.implicitWidth + 24
            radius: 12
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.topMargin: panel.embedded ? 0 : 5
            color: panel.embedded ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.05)

            Text {
                id: countLabel
                objectName: "libraryCountLabel"
                anchors.centerIn: parent
                text: panel.model ? panel.model.countLabel : qsTr("0 张")
                color: panel.embedded ? "#B8B8B8" : "#6A6A6A"
                font.pixelSize: 12
            }
        }
    }

    Item {
        id: contentRow
        anchors.top: headerBlock.bottom
        anchors.topMargin: panel.embedded ? 12 : 16
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom

        Rectangle {
            id: folderTree
            objectName: "libraryFolderTree"
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: 230
            radius: 10
            color: panel.folderPanelColor
            border.width: panel.embedded ? 1 : 0
            border.color: panel.folderPanelBorder

            Flickable {
                id: folderFlick
                objectName: "libraryFolderScroll"
                anchors.fill: parent
                anchors.margins: 8
                clip: true
                contentWidth: width
                contentHeight: folderColumn.height
                boundsBehavior: Flickable.StopAtBounds

                Column {
                    id: folderColumn
                    width: folderFlick.width
                    height: folderRepeater.count * 28

                    Repeater {
                        id: folderRepeater
                        objectName: "libraryFolderRepeater"
                        model: panel.model ? panel.model.folderNodes : []

                        delegate: Item {
                            id: folderRow
                            objectName: modelData.kind === 0
                                ? "libraryFolderAllItem"
                                : (modelData.kind === 2
                                   ? "libraryFolderUnclassifiedItem"
                                   : "libraryFolderItem")
                            width: folderColumn.width
                            height: 28

                            property var nodeData: modelData
                            property int filterKind: modelData.kind
                            property string folderPath: modelData.path || ""
                            property bool nodeSelected: modelData.selected
                            property bool nodeExpanded: modelData.expanded

                            Rectangle {
                                id: rowBackground
                                anchors.fill: parent
                                radius: 6
                                color: modelData.selected
                                    ? (panel.embedded
                                       ? Qt.rgba(143 / 255, 191 / 255, 159 / 255, 0.18)
                                       : Qt.rgba(47 / 255, 111 / 255, 235 / 255, 0.12))
                                    : (rowArea.containsMouse
                                       ? (panel.embedded
                                          ? Qt.rgba(1, 1, 1, 0.06)
                                          : Qt.rgba(47 / 255, 111 / 255, 235 / 255, 0.06))
                                       : "transparent")
                            }

                            MouseArea {
                                id: rowArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (panel.model)
                                        panel.model.selectFilter(modelData.kind,
                                                                modelData.path || "")
                                }
                            }

                            Item {
                                id: leading
                                visible: modelData.kind === 1
                                anchors.left: parent.left
                                anchors.leftMargin: modelData.depth * 16 + 4
                                anchors.verticalCenter: parent.verticalCenter
                                width: modelData.kind === 1
                                    ? (modelData.hasChildren ? 30 : 16)
                                    : 0
                                height: 22

                                Item {
                                    id: arrowButton
                                    visible: modelData.hasChildren
                                    anchors.left: parent.left
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 14
                                    height: 22

                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData.expanded ? "▾" : "▸"
                                        color: panel.folderTextColor
                                        font.pixelSize: 11
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            if (panel.model)
                                                panel.model.toggleFolder(modelData.path || "")
                                        }
                                    }
                                }

                                Item {
                                    id: folderIcon
                                    anchors.left: parent.left
                                    anchors.leftMargin: modelData.hasChildren ? 14 : 0
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 16
                                    height: 16

                                    Rectangle {
                                        x: 1
                                        y: 2
                                        width: 7
                                        height: 3
                                        radius: 1
                                        color: "#5B8F6A"
                                    }
                                    Rectangle {
                                        x: 0
                                        y: 4
                                        width: 15
                                        height: 10
                                        radius: 2
                                        color: "#5B8F6A"
                                    }
                                }
                            }

                            Text {
                                id: folderLabel
                                anchors.left: leading.right
                                anchors.leftMargin: 4
                                anchors.right: parent.right
                                anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                text: modelData.label || ""
                                color: modelData.selected
                                    ? panel.folderSelectedColor
                                    : (rowArea.containsMouse
                                       ? (panel.embedded ? "#F0F0F0" : "#2B2B2B")
                                       : panel.folderTextColor)
                                font.pixelSize: 13
                                elide: Text.ElideRight
                                maximumLineCount: 1
                            }
                        }
                    }
                }
            }
        }

        Item {
            id: notePane
            anchors.left: folderTree.right
            anchors.leftMargin: 16
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom

            Flickable {
                id: noteScroll
                objectName: "libraryNoteScroll"
                anchors.fill: parent
                clip: true
                contentWidth: width
                contentHeight: noteColumn.height
                boundsBehavior: Flickable.StopAtBounds

                Column {
                    id: noteColumn
                    objectName: "libraryRowsContainer"
                    width: noteScroll.width
                    height: noteRepeater.count * 59

                    Repeater {
                        id: noteRepeater
                        objectName: "libraryNoteRepeater"
                        model: panel.model ? panel.model.noteRows : []

                        delegate: Item {
                            id: noteRow
                            objectName: "libraryNoteRow"
                            width: noteColumn.width
                            height: 59

                            property string noteId: model.noteId
                            property string rowTitle: model.title
                            property string rowMeta: model.meta
                            property color rowColor: model.color

                            Item {
                                id: rowBody
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                height: 58

                                Rectangle {
                                    id: colorDot
                                    objectName: "libraryNoteColorDot"
                                    anchors.left: parent.left
                                    anchors.leftMargin: 4
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 12
                                    height: 12
                                    radius: 6
                                    color: model.color
                                }

                                Item {
                                    id: textBlock
                                    anchors.left: colorDot.right
                                    anchors.leftMargin: 12
                                    anchors.right: viewButton.left
                                    anchors.rightMargin: 12
                                    anchors.verticalCenter: parent.verticalCenter
                                    height: titleText.implicitHeight + 3 + metaText.implicitHeight

                                    Text {
                                        id: titleText
                                        objectName: "libraryNoteTitle"
                                        width: parent.width
                                        text: model.title
                                        color: panel.noteTitleColor
                                        font.pixelSize: 14
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideRight
                                        maximumLineCount: 1
                                    }

                                    Text {
                                        id: metaText
                                        objectName: "libraryNoteMeta"
                                        anchors.top: titleText.bottom
                                        anchors.topMargin: 3
                                        width: parent.width
                                        text: model.meta
                                        color: panel.noteMetaColor
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                        maximumLineCount: 1
                                    }
                                }

                                Item {
                                    id: viewButton
                                    objectName: "libraryViewButton"
                                    anchors.right: deleteButton.left
                                    anchors.rightMargin: 2
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: viewLabel.implicitWidth + 20
                                    height: 28

                                    property string noteId: noteRow.noteId

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: 6
                                        color: viewArea.containsMouse
                                            ? (panel.embedded
                                               ? Qt.rgba(1, 1, 1, 0.08)
                                               : Qt.rgba(47 / 255, 111 / 255, 235 / 255, 0.08))
                                            : "transparent"
                                    }

                                    Text {
                                        id: viewLabel
                                        anchors.centerIn: parent
                                        text: qsTr("查看")
                                        color: panel.viewButtonColor
                                        font.pixelSize: 12
                                    }

                                    MouseArea {
                                        id: viewArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            if (panel.model)
                                                panel.model.viewNote(noteRow.noteId)
                                        }
                                    }
                                }

                                Item {
                                    id: deleteButton
                                    objectName: "libraryDeleteButton"
                                    anchors.right: parent.right
                                    anchors.rightMargin: 4
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 30
                                    height: 28

                                    property string noteId: noteRow.noteId

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: 6
                                        color: deleteArea.containsMouse
                                            ? (panel.embedded
                                               ? Qt.rgba(1, 1, 1, 0.08)
                                               : Qt.rgba(47 / 255, 111 / 255, 235 / 255, 0.08))
                                            : "transparent"
                                    }

                                    Item {
                                        id: trashIcon
                                        anchors.centerIn: parent
                                        width: 16
                                        height: 16
                                        property color iconColor: panel.deleteButtonColor

                                        Rectangle {
                                            x: 0
                                            y: 2
                                            width: 16
                                            height: 2
                                            radius: 1
                                            color: trashIcon.iconColor
                                        }
                                        Rectangle {
                                            x: 5
                                            y: 0
                                            width: 6
                                            height: 2
                                            radius: 1
                                            color: trashIcon.iconColor
                                        }
                                        Rectangle {
                                            x: 2
                                            y: 5
                                            width: 12
                                            height: 11
                                            radius: 2
                                            color: "transparent"
                                            border.color: trashIcon.iconColor
                                            border.width: 1
                                        }
                                        Rectangle {
                                            x: 5
                                            y: 7
                                            width: 1.5
                                            height: 7
                                            color: trashIcon.iconColor
                                        }
                                        Rectangle {
                                            x: 9.5
                                            y: 7
                                            width: 1.5
                                            height: 7
                                            color: trashIcon.iconColor
                                        }
                                    }

                                    MouseArea {
                                        id: deleteArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            if (panel.model)
                                                panel.model.deleteNote(noteRow.noteId)
                                        }
                                    }
                                }
                            }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                height: 1
                                color: panel.embedded
                                    ? Qt.rgba(1, 1, 1, 0.07)
                                    : Qt.rgba(0, 0, 0, 0.07)
                            }
                        }
                    }
                }
            }

            Text {
                id: emptyLabel
                objectName: "libraryEmptyLabel"
                anchors.top: parent.top
                anchors.topMargin: 60
                anchors.horizontalCenter: parent.horizontalCenter
                visible: panel.model ? panel.model.emptyVisible : true
                text: panel.model ? panel.model.emptyText : qsTr("暂无便签")
                color: "#8A8A8A"
                font.pixelSize: 13
            }
        }
    }
}
