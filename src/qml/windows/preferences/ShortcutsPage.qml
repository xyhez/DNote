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
            text: qsTr("快捷键")
            color: "#F4F4F4"
            font.pixelSize: 24
            font.weight: Font.Bold
        }

        Item { width: 1; height: 4 }

        Text {
            text: qsTr("全局快捷键")
            color: "#CFCFCF"
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }

        PrefsCard {
            width: content.width

            PrefsRow {
                title: qsTr("新建便签")
                description: qsTr("在任何应用中快速创建便签。")
                PrefsShortcutEdit {
                    objectName: "newShortcutEdit"
                    text: preferencesModel.newShortcut
                    onCommitRequested: (sequence) => preferencesModel.commitShortcut("new", sequence)
                }
            }
            PrefsRow {
                title: qsTr("显示所有便签")
                description: qsTr("显示桌面上的所有便签。")
                PrefsShortcutEdit {
                    objectName: "showAllShortcutEdit"
                    text: preferencesModel.showAllShortcut
                    onCommitRequested: (sequence) => preferencesModel.commitShortcut("showAll", sequence)
                }
            }
            PrefsRow {
                title: qsTr("隐藏所有便签")
                description: qsTr("隐藏桌面上的所有便签。")
                PrefsShortcutEdit {
                    objectName: "hideAllShortcutEdit"
                    text: preferencesModel.hideAllShortcut
                    onCommitRequested: (sequence) => preferencesModel.commitShortcut("hideAll", sequence)
                }
            }
            PrefsRow {
                title: qsTr("回忆便签")
                description: qsTr("打开回忆便签窗口。")
                PrefsShortcutEdit {
                    objectName: "recallShortcutEdit"
                    text: preferencesModel.recallShortcut
                    onCommitRequested: (sequence) => preferencesModel.commitShortcut("recall", sequence)
                }
            }
            PrefsRow {
                title: qsTr("功能中心")
                description: qsTr("快速唤醒功能中心窗口。")
                last: true
                PrefsShortcutEdit {
                    objectName: "featureCenterShortcutEdit"
                    text: preferencesModel.featureCenterShortcut
                    onCommitRequested: (sequence) => preferencesModel.commitShortcut("featureCenter", sequence)
                }
            }
        }

        Item {
            width: content.width
            height: 36

            PrefsButton {
                objectName: "restoreDefaultsButton"
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("恢复默认")
                flat: true
                onClicked: preferencesModel.restoreShortcutDefaults()
            }
        }
    }
}
