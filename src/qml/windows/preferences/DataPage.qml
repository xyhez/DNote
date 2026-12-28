import QtQuick

Item {
    id: root

    implicitHeight: content.implicitHeight + 54
    height: implicitHeight

    Column {
        id: content
        x: 34
        y: 26
        width: root.width - 64
        spacing: 12

        Text {
            text: qsTr("数据")
            color: "#F4F4F4"
            font.pixelSize: 24
            font.weight: Font.Bold
        }

        Item { width: 1; height: 4 }

        Text {
            text: qsTr("本地存储")
            color: "#CFCFCF"
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }

        PrefsCard {
            width: content.width

            Item {
                width: parent.width
                height: 78

                Rectangle {
                    id: dataIcon
                    x: 20
                    y: 17
                    width: 44
                    height: 44
                    radius: 10
                    color: "#248FBF9F"

                    Text {
                        anchors.centerIn: parent
                        text: "≡"
                        color: "#8FBF9F"
                        font.pixelSize: 22
                        font.weight: Font.DemiBold
                    }
                }

                Item {
                    x: 78
                    y: 14
                    width: parent.width - 78 - 20
                    height: dataText.implicitHeight

                    Column {
                        id: dataText
                        width: parent.width
                        spacing: 3

                        Text {
                            width: parent.width
                            text: qsTr("数据保存在这台电脑")
                            color: "#F0F0F0"
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            wrapMode: Text.Wrap
                        }

                        Text {
                            width: parent.width
                            text: qsTr("便签数据库保存在这台电脑；启用 AI 功能或便签记忆时，所选文本或便签正文会发送到 OpenCode 配置的 AI 提供方。")
                            color: "#989898"
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: "#12FFFFFF"
            }

            Item {
                width: parent.width
                height: 60

                Text {
                    objectName: "dataCountsLabel"
                    anchors.left: parent.left
                    anchors.leftMargin: 20
                    anchors.right: openDataButton.left
                    anchors.rightMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    text: preferencesModel.dataCountsText
                    color: "#989898"
                    font.pixelSize: 11
                    elide: Text.ElideRight
                }

                PrefsButton {
                    id: openDataButton
                    objectName: "openDataDirButton"
                    anchors.right: parent.right
                    anchors.rightMargin: 20
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("在文件管理器中显示")
                    onClicked: preferencesModel.requestOpenDataDir()
                }
            }
        }

        Text {
            width: content.width
            text: qsTr("数据文件由 DNote 管理，直接修改或移动可能导致内容无法读取。")
            color: "#7E7E7E"
            font.pixelSize: 10
            wrapMode: Text.Wrap
        }
    }
}
