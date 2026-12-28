import QtQuick
import DNote.Ui 1.0

Item {
    id: root
    width: 404
    height: 432
    objectName: "transferProgressDialog"
    focus: true

    component StatusIcon: Item {
        id: icon
        width: 18
        height: 18
        property int state: 0

        Rectangle {
            anchors.fill: parent
            radius: 9
            color: "transparent"
            border.width: 1.5
            border.color: icon.state === 0 ? "#7E7E7E"
                        : icon.state === 1 ? "#C4C4C4"
                        : icon.state === 2 ? "#CDCDCD" : "#FF6868"
        }

        Text {
            visible: icon.state === 2
            anchors.centerIn: parent
            text: "✓"
            color: "#CDCDCD"
            font.pixelSize: 11
            font.bold: true
        }

        Text {
            visible: icon.state === 3
            anchors.centerIn: parent
            text: "✕"
            color: "#FF6868"
            font.pixelSize: 11
            font.bold: true
        }

        Item {
            visible: icon.state === 1
            anchors.fill: parent

            RotationAnimation on rotation {
                running: icon.state === 1
                loops: Animation.Infinite
                from: 0
                to: 360
                duration: 900
            }

            Rectangle {
                width: 4
                height: 4
                radius: 2
                color: "#C4C4C4"
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.top
                anchors.topMargin: 1
            }
        }
    }

    Keys.onEscapePressed: (event) => {
        transferModel.requestClose()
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
                    objectName: "transferTitle"
                    anchors.left: parent.left
                    anchors.leftMargin: 28
                    anchors.right: closeButton.left
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    text: transferModel.titleText
                    color: "#E4E4E4"
                    font.pixelSize: 15
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                }

                Rectangle {
                    id: closeButton
                    objectName: "transferCloseButton"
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
                        onClicked: transferModel.requestClose()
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
                contentHeight: rowsColumn.height + 16
                boundsBehavior: Flickable.StopAtBounds

                Column {
                    id: rowsColumn
                    x: 20
                    y: 8
                    width: scrollArea.width - 40
                    spacing: 2

                    Repeater {
                        model: transferModel.rows

                        delegate: Rectangle {
                            id: rowRoot
                            objectName: "transferRow_" + modelData.index
                            width: rowsColumn.width
                            height: 52
                            color: "transparent"

                            property int rowIndex: modelData.index
                            property int rowStatus: transferModel.statusCodes[rowIndex] || 0
                            property string fileName: modelData.fileName
                            property string statusText: transferModel.statusTexts[rowIndex] || ""
                            property string detail: transferModel.details[rowIndex] || ""

                            Rectangle {
                                id: fileIcon
                                objectName: "transferFileIcon_" + rowRoot.rowIndex
                                anchors.left: parent.left
                                anchors.leftMargin: 4
                                anchors.verticalCenter: parent.verticalCenter
                                width: 24
                                height: 24
                                radius: 4
                                color: "#14FFFFFF"
                                Text {
                                    anchors.centerIn: parent
                                    text: "MD"
                                    color: "#D2D2D2"
                                    font.pixelSize: 9
                                    font.bold: true
                                }
                            }

                            Column {
                                anchors.left: fileIcon.right
                                anchors.leftMargin: 10
                                anchors.right: statusLabel.left
                                anchors.rightMargin: 10
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 2

                                Text {
                                    objectName: "transferFileName_" + rowRoot.rowIndex
                                    width: parent.width
                                    text: rowRoot.fileName
                                    color: "#E6E6E6"
                                    font.pixelSize: 14
                                    elide: Text.ElideRight
                                    maximumLineCount: 1
                                }

                                Text {
                                    objectName: "transferDetail_" + rowRoot.rowIndex
                                    width: parent.width
                                    visible: rowRoot.detail.length > 0
                                    text: rowRoot.detail
                                    color: rowRoot.rowStatus === 3 ? "#FF8989" : "#8A8A8A"
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                    maximumLineCount: 1
                                }
                            }

                            Text {
                                id: statusLabel
                                objectName: "transferStatus_" + rowRoot.rowIndex
                                anchors.right: indicator.left
                                anchors.rightMargin: 10
                                anchors.verticalCenter: parent.verticalCenter
                                visible: rowRoot.statusText.length > 0
                                text: rowRoot.statusText
                                color: rowRoot.rowStatus === 3 ? "#FF6868"
                                     : rowRoot.rowStatus === 1 ? "#B8B8B8" : "#7E7E7E"
                                font.pixelSize: 12
                            }

                            StatusIcon {
                                id: indicator
                                objectName: "transferIndicator_" + rowRoot.rowIndex
                                anchors.right: parent.right
                                anchors.rightMargin: 4
                                anchors.verticalCenter: parent.verticalCenter
                                state: rowRoot.rowStatus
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

                StatusIcon {
                    id: footerIndicator
                    objectName: "transferFooterIndicator"
                    anchors.left: parent.left
                    anchors.leftMargin: 24
                    anchors.verticalCenter: parent.verticalCenter
                    state: transferModel.footerState
                }

                Text {
                    id: footerLabel
                    objectName: "transferFooterLabel"
                    anchors.left: footerIndicator.right
                    anchors.leftMargin: 8
                    anchors.right: viewButton.left
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    text: transferModel.footerText
                    color: transferModel.footerState === 3 ? "#FF8989" : "#B8B8B8"
                    font.pixelSize: 13
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                Rectangle {
                    id: viewButton
                    objectName: "transferViewButton"
                    anchors.right: parent.right
                    anchors.rightMargin: 20
                    anchors.verticalCenter: parent.verticalCenter
                    width: 62
                    height: 30
                    radius: 6
                    visible: transferModel.viewButtonVisible
                    enabled: transferModel.viewButtonVisible
                    color: viewArea.containsMouse ? "#14D181" : "#00C471"
                    Text {
                        anchors.centerIn: parent
                        text: qsTr("查看")
                        color: "#082116"
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }
                    MouseArea {
                        id: viewArea
                        anchors.fill: parent
                        enabled: transferModel.viewButtonVisible
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: transferModel.requestView()
                    }
                }
            }
        }
    }
}
