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
            text: qsTr("软件更新")
            color: "#F4F4F4"
            font.pixelSize: 24
            font.weight: Font.Bold
        }

        Item { width: 1; height: 4 }

        Text {
            text: qsTr("版本与更新")
            color: "#CFCFCF"
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }

        PrefsCard {
            width: content.width

            Item {
                width: parent.width
                height: Math.max(versionText.implicitHeight, updateCheckButton.height) + 28

                Item {
                    id: versionText
                    x: 20
                    y: 14
                    width: parent.width - 40 - updateCheckButton.width - 16
                    implicitHeight: versionColumn.implicitHeight
                    height: implicitHeight

                    Column {
                        id: versionColumn
                        width: parent.width
                        spacing: 3

                        Text {
                            objectName: "updateCurrentVersionLabel"
                            width: parent.width
                            text: preferencesModel.updateCurrentVersionLabel
                            color: "#F0F0F0"
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            wrapMode: Text.Wrap
                        }

                        Text {
                            width: parent.width
                            text: qsTr("从 NoteServer 检查新版本；下载后校验 SHA-256，确认后再安装并重启。")
                            color: "#989898"
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }
                    }
                }

                PrefsButton {
                    id: updateCheckButton
                    objectName: "updateCheckButton"
                    anchors.right: parent.right
                    anchors.rightMargin: 20
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("检查更新")
                    enabled: preferencesModel.updateCheckEnabled
                    onClicked: preferencesModel.checkUpdate()
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: "#12FFFFFF"
            }

            PrefsRow {
                title: qsTr("自动检查更新")
                description: qsTr("启动后后台静默检查；发现新版本只在功能中心提示，不会自动下载或安装。")
                last: true
                PrefsToggle {
                    objectName: "updateAutoCheckCheckbox"
                    checked: preferencesModel.updateAutoCheck
                    enabled: preferencesModel.updateAutoCheckEnabled
                    onClicked: preferencesModel.toggleUpdateAutoCheck()
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: "#12FFFFFF"
            }

            Item {
                width: parent.width
                height: updateStatusLabel.implicitHeight + 22

                Text {
                    id: updateStatusLabel
                    objectName: "updateStatusLabel"
                    x: 20
                    y: 10
                    width: parent.width - 40
                    text: preferencesModel.updateStatusMessage
                    color: "#989898"
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }
            }

            Item {
                width: parent.width
                height: preferencesModel.updateProgressVisible ? 26 : 0
                visible: preferencesModel.updateProgressVisible

                Rectangle {
                    id: updateProgressBar
                    objectName: "updateProgressBar"
                    x: 20
                    y: 0
                    width: parent.width - 40
                    height: 16
                    radius: 4
                    color: "#2A2A2A"
                    visible: preferencesModel.updateProgressVisible

                    readonly property int value: preferencesModel.updateProgressValue
                    readonly property string text: preferencesModel.updateProgressText
                    readonly property bool indeterminate: preferencesModel.updateProgressIndeterminate

                    Rectangle {
                        x: 0
                        y: 0
                        height: parent.height
                        radius: 4
                        color: "#8FBF9F"
                        width: updateProgressBar.indeterminate
                               ? updateProgressBar.width * 0.3
                               : updateProgressBar.width * Math.max(0, Math.min(100, updateProgressBar.value)) / 100
                    }

                    Text {
                        anchors.centerIn: parent
                        text: preferencesModel.updateProgressText
                        color: "#DDDDDD"
                        font.pixelSize: 10
                    }
                }
            }

            Item {
                width: parent.width
                height: preferencesModel.updateReleaseNotesVisible ? updateNotesLabel.implicitHeight + 10 : 0
                visible: preferencesModel.updateReleaseNotesVisible

                Text {
                    id: updateNotesLabel
                    objectName: "updateNotesLabel"
                    x: 20
                    y: 0
                    width: parent.width - 40
                    visible: preferencesModel.updateReleaseNotesVisible
                    text: preferencesModel.updateReleaseNotes
                    textFormat: Text.PlainText
                    color: "#B8B8B8"
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }

            Item {
                width: parent.width
                height: preferencesModel.updateInstallHintVisible ? updateInstallHintLabel.implicitHeight + 10 : 0
                visible: preferencesModel.updateInstallHintVisible

                Text {
                    id: updateInstallHintLabel
                    objectName: "updateInstallHintLabel"
                    x: 20
                    y: 0
                    width: parent.width - 40
                    visible: preferencesModel.updateInstallHintVisible
                    text: preferencesModel.updateInstallHintText
                    color: "#D9A45B"
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }
            }

            Item {
                width: parent.width
                height: updateActions.implicitHeight + 10

                Row {
                    id: updateActions
                    x: 20
                    y: 2
                    spacing: 8
                    width: implicitWidth
                    height: implicitHeight

                    PrefsButton {
                        objectName: "updateDownloadButton"
                        text: qsTr("下载并安装")
                        visible: preferencesModel.updateDownloadVisible
                        enabled: preferencesModel.updateDownloadEnabled
                        onClicked: preferencesModel.downloadUpdate()
                    }
                    PrefsButton {
                        objectName: "updateCancelButton"
                        text: qsTr("取消下载")
                        visible: preferencesModel.updateCancelVisible
                        enabled: preferencesModel.updateCancelEnabled
                        onClicked: preferencesModel.cancelUpdateDownload()
                    }
                    PrefsButton {
                        objectName: "updateInstallButton"
                        text: qsTr("安装并重启")
                        visible: preferencesModel.updateInstallVisible
                        enabled: preferencesModel.updateInstallEnabled
                        tooltipText: preferencesModel.updateInstallTooltip
                        onClicked: preferencesModel.installUpdate()
                    }
                    PrefsButton {
                        objectName: "updateSkipButton"
                        text: qsTr("跳过此版本")
                        visible: preferencesModel.updateSkipVisible
                        enabled: preferencesModel.updateSkipEnabled
                        onClicked: preferencesModel.skipUpdateVersion()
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
                height: updateFooterHint.implicitHeight + 24

                Text {
                    id: updateFooterHint
                    x: 20
                    y: 10
                    width: parent.width - 40
                    text: qsTr("更新包下载到系统临时目录并校验完整性与 SHA-256；安装时会退出当前 DNote 并在完成后重启。")
                    color: "#989898"
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }
            }
        }
    }
}
