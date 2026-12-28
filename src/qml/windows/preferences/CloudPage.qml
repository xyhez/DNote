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
            text: qsTr("云同步")
            color: "#F4F4F4"
            font.pixelSize: 24
            font.weight: Font.Bold
        }

        Item { width: 1; height: 4 }

        Text {
            text: qsTr("NoteServer 账号")
            color: "#CFCFCF"
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }

        PrefsCard {
            width: content.width

            PrefsRow {
                title: qsTr("服务器")
                description: qsTr("登录后可将便签、记忆和图片保存到自己的 NoteServer；密码只用于本次登录/注册，不会写入配置。")
                PrefsInput {
                    objectName: "cloudServerEdit"
                    placeholder: "https://8.141.113.19"
                    text: preferencesModel.cloudServerUrl
                    enabled: !preferencesModel.cloudBusy
                    onEdited: (value) => preferencesModel.setCloudServerUrl(value)
                }
            }
            PrefsRow {
                title: qsTr("账号")
                description: ""
                PrefsInput {
                    objectName: "cloudUserEdit"
                    placeholder: "3–32 位小写字母、数字或 _ . -"
                    text: preferencesModel.cloudUsername
                    enabled: !preferencesModel.cloudBusy
                    onEdited: (value) => preferencesModel.setCloudUsername(value)
                }
            }
            PrefsRow {
                title: qsTr("密码")
                description: ""
                PrefsInput {
                    objectName: "cloudPasswordEdit"
                    placeholder: qsTr("至少 8 位，只用于登录/注册，不会保存")
                    passwordMode: true
                    text: preferencesModel.cloudPassword
                    enabled: !preferencesModel.cloudBusy
                    onEdited: (value) => preferencesModel.setCloudPassword(value)
                }
            }
            PrefsRow {
                title: qsTr("自动云同步")
                description: qsTr("登录后默认开启：本地修改自动上传；云端有新版本且本地没有未同步修改时自动恢复；双方都有修改时会暂停并提示手动处理。")
                PrefsToggle {
                    objectName: "cloudAutoSyncCheckbox"
                    checked: preferencesModel.cloudAutoSync
                    enabled: !preferencesModel.cloudBusy
                    onClicked: preferencesModel.toggleCloudAutoSync()
                }
            }

            Item {
                width: parent.width
                height: 48

                Row {
                    x: 20
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8
                    width: implicitWidth
                    height: implicitHeight

                    PrefsButton {
                        objectName: "cloudLoginButton"
                        text: qsTr("登录")
                        enabled: !preferencesModel.cloudBusy
                        onClicked: preferencesModel.loginCloud()
                    }
                    PrefsButton {
                        objectName: "cloudRegisterButton"
                        text: qsTr("注册并登录")
                        enabled: !preferencesModel.cloudBusy
                        onClicked: preferencesModel.registerCloud()
                    }
                    PrefsButton {
                        objectName: "cloudLogoutButton"
                        text: qsTr("退出登录")
                        enabled: !preferencesModel.cloudBusy && preferencesModel.cloudLoggedIn
                        onClicked: preferencesModel.logoutCloud()
                    }
                }
            }

            Item {
                width: parent.width
                height: cloudStatusLabel.implicitHeight + 10

                Text {
                    id: cloudStatusLabel
                    objectName: "cloudStatusLabel"
                    x: 20
                    y: 0
                    width: parent.width - 40
                    text: preferencesModel.cloudStatusMessage
                    color: "#989898"
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: "#12FFFFFF"
            }

            Item {
                width: parent.width
                height: 48

                Row {
                    x: 20
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8
                    width: implicitWidth
                    height: implicitHeight

                    PrefsButton {
                        objectName: "cloudUploadButton"
                        text: qsTr("上传到云端")
                        enabled: !preferencesModel.cloudBusy && preferencesModel.cloudLoggedIn
                        onClicked: preferencesModel.uploadCloud()
                    }
                    PrefsButton {
                        objectName: "cloudRestoreButton"
                        text: qsTr("从云端恢复")
                        enabled: !preferencesModel.cloudBusy && preferencesModel.cloudLoggedIn
                        onClicked: preferencesModel.restoreCloud()
                    }
                    PrefsButton {
                        objectName: "cloudCancelButton"
                        text: qsTr("取消")
                        enabled: preferencesModel.cloudBusy && preferencesModel.cloudCancelEnabled
                        onClicked: preferencesModel.cancelCloud()
                    }
                }
            }

            Item {
                width: parent.width
                height: cloudHint.implicitHeight + 14

                Text {
                    id: cloudHint
                    x: 20
                    y: 0
                    width: parent.width - 40
                    text: qsTr("上传前会先检查云端版本，若云端已有新版本会询问是否覆盖；恢复会用云端快照替换本地便签、记忆和图片，当前数据会先备份到 backup/cloud-restore-*。开启自动云同步后，会在本地修改或云端更新时自动双向同步，双方都有修改时暂停并提示手动处理。")
                    color: "#989898"
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }
            }
        }
    }
}
