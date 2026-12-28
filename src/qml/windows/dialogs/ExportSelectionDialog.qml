import QtQuick
import DNote.Ui 1.0

Item {
    id: root
    width: 430
    height: 520
    objectName: "exportSelectionDialog"
    focus: true

    Keys.onEscapePressed: (event) => {
        exportSelectionModel.cancel()
        event.accepted = true
    }

    GlassCard {
        anchors.fill: parent
        radius: 10
        paper: "#FC1E1E1E"
        borderColor: "#12FFFFFF"
        shadowOpacity: 0.45
        shadowBlur: 0.8
        shadowVerticalOffset: 6
        contentMargin: 0

        Item {
            anchors.fill: parent

            Item {
                id: header
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 68

                Text {
                    id: titleLabel
                    objectName: "exportSelectionTitle"
                    anchors.left: parent.left
                    anchors.leftMargin: 26
                    anchors.right: closeButton.left
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("选择要导出的便签")
                    color: "#E4E4E4"
                    font.pixelSize: 15
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                }

                Rectangle {
                    id: closeButton
                    objectName: "exportSelectionCloseButton"
                    anchors.right: parent.right
                    anchors.rightMargin: 14
                    anchors.verticalCenter: parent.verticalCenter
                    width: 28
                    height: 28
                    radius: 6
                    color: closeArea.containsMouse ? "#14FFFFFF" : "transparent"
                    Text {
                        anchors.centerIn: parent
                        text: "✕"
                        color: "#A7A7A7"
                        font.pixelSize: 14
                    }
                    MouseArea {
                        id: closeArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: exportSelectionModel.cancel()
                    }
                }
            }

            Flickable {
                id: scrollArea
                anchors.top: header.bottom
                anchors.bottom: separator.top
                anchors.left: parent.left
                anchors.right: parent.right
                clip: true
                contentWidth: width
                contentHeight: rowsColumn.height + 20
                boundsBehavior: Flickable.StopAtBounds

                Column {
                    id: rowsColumn
                    x: 20
                    y: 10
                    width: scrollArea.width - 40
                    spacing: 2

                    Repeater {
                        model: exportSelectionModel.rows

                        delegate: Rectangle {
                            id: rowRoot
                            objectName: "exportSelectionRow_" + modelData.index
                            width: rowsColumn.width
                            height: 56
                            radius: 6
                            color: rowArea.containsMouse ? "#08FFFFFF" : "transparent"

                            property int rowIndex: modelData.index
                            property string noteId: modelData.id
                            property bool selected: exportSelectionModel.selectedIds.indexOf(modelData.id) >= 0
                            property string title: modelData.title
                            property string timeText: modelData.timeText
                            property bool stored: modelData.stored
                            property string colorHex: modelData.colorHex

                            MouseArea {
                                id: rowArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: exportSelectionModel.toggleRow(rowRoot.rowIndex)
                            }

                            Rectangle {
                                id: checkBox
                                objectName: "exportSelectionCheck_" + rowRoot.rowIndex
                                anchors.left: parent.left
                                anchors.leftMargin: 2
                                anchors.verticalCenter: parent.verticalCenter
                                width: 22
                                height: 22
                                radius: 4
                                property bool checked: rowRoot.selected
                                color: checkBox.checked ? "#00C471" : "#2A2A2A"
                                border.color: checkBox.checked ? "#00C471" : "#787878"
                                border.width: 1.5

                                Text {
                                    visible: checkBox.checked
                                    anchors.centerIn: parent
                                    text: "✓"
                                    color: "#082116"
                                    font.pixelSize: 13
                                    font.bold: true
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: exportSelectionModel.toggleRow(rowRoot.rowIndex)
                                }
                            }

                            Rectangle {
                                id: colorDot
                                anchors.left: checkBox.right
                                anchors.leftMargin: 10
                                anchors.verticalCenter: parent.verticalCenter
                                width: 12
                                height: 12
                                radius: 6
                                color: rowRoot.colorHex
                            }

                            Column {
                                anchors.left: colorDot.right
                                anchors.leftMargin: 10
                                anchors.right: storedBadge.visible ? storedBadge.left : parent.right
                                anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 2

                                Text {
                                    objectName: "exportSelectionNoteTitle_" + rowRoot.rowIndex
                                    width: parent.width
                                    text: rowRoot.title
                                    color: "#E6E6E6"
                                    font.pixelSize: 14
                                    elide: Text.ElideRight
                                    maximumLineCount: 1
                                }

                                Text {
                                    objectName: "exportSelectionNoteTime_" + rowRoot.rowIndex
                                    width: parent.width
                                    text: rowRoot.timeText
                                    color: "#8A8A8A"
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                    maximumLineCount: 1
                                }
                            }

                            Rectangle {
                                id: storedBadge
                                anchors.right: parent.right
                                anchors.rightMargin: 6
                                anchors.verticalCenter: parent.verticalCenter
                                visible: rowRoot.stored
                                width: storedLabel.implicitWidth + 16
                                height: 22
                                radius: 9
                                color: "#14FFFFFF"

                                Text {
                                    id: storedLabel
                                    anchors.centerIn: parent
                                    text: qsTr("已入库")
                                    color: "#A8A8A8"
                                    font.pixelSize: 11
                                }
                            }
                        }
                    }
                }
            }

            Rectangle {
                id: separator
                anchors.bottom: footer.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: "#1FFFFFFF"
            }

            Item {
                id: footer
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                height: 64

                Rectangle {
                    id: selectAllButton
                    objectName: "exportSelectAllButton"
                    property string text: exportSelectionModel.selectAllButtonText
                    enabled: exportSelectionModel.rowCount > 0
                    anchors.left: parent.left
                    anchors.leftMargin: 22
                    anchors.verticalCenter: parent.verticalCenter
                    width: selectAllLabel.implicitWidth + 12
                    height: 28
                    radius: 6
                    color: selectAllArea.containsMouse ? "#14FFFFFF" : "transparent"

                    Text {
                        id: selectAllLabel
                        anchors.centerIn: parent
                        text: selectAllButton.text
                        color: selectAllButton.enabled
                               ? (selectAllArea.containsMouse ? "#E6E6E6" : "#B8B8B8")
                               : "#6A6A6A"
                        font.pixelSize: 13
                    }

                    MouseArea {
                        id: selectAllArea
                        anchors.fill: parent
                        enabled: selectAllButton.enabled
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: exportSelectionModel.toggleSelectAll()
                    }
                }

                Rectangle {
                    id: cancelButton
                    objectName: "exportCancelButton"
                    anchors.right: exportButton.left
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    width: 62
                    height: 30
                    radius: 6
                    color: cancelArea.containsMouse ? "#14FFFFFF" : "transparent"
                    border.color: "#29FFFFFF"
                    border.width: 1

                    Text {
                        anchors.centerIn: parent
                        text: qsTr("取消")
                        color: "#C8C8C8"
                        font.pixelSize: 13
                    }

                    MouseArea {
                        id: cancelArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: exportSelectionModel.cancel()
                    }
                }

                Rectangle {
                    id: exportButton
                    objectName: "exportConfirmButton"
                    property string text: exportSelectionModel.exportButtonText
                    enabled: exportSelectionModel.exportButtonEnabled
                    anchors.right: parent.right
                    anchors.rightMargin: 18
                    anchors.verticalCenter: parent.verticalCenter
                    width: 86
                    height: 30
                    radius: 6
                    color: !exportButton.enabled
                           ? "#3A4A42"
                           : (exportArea.containsMouse ? "#14D181" : "#00C471")

                    Text {
                        anchors.centerIn: parent
                        text: exportButton.text
                        color: exportButton.enabled ? "#082116" : "#7B9387"
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }

                    MouseArea {
                        id: exportArea
                        anchors.fill: parent
                        enabled: exportButton.enabled
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: exportSelectionModel.requestExport()
                    }
                }
            }
        }
    }
}
