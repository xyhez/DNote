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
            text: qsTr("便签与操作")
            color: "#F4F4F4"
            font.pixelSize: 24
            font.weight: Font.Bold
        }

        Item { width: 1; height: 4 }

        Text {
            text: qsTr("常用操作")
            color: "#CFCFCF"
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }

        PrefsCard {
            width: content.width

            PrefsRow {
                title: qsTr("新建便签")
                description: qsTr("选择位置后创建一个新的桌面便签。")
                PrefsButton {
                    objectName: "actionNewNoteButton"
                    text: qsTr("新建")
                    tooltipText: qsTr("新建便签")
                    onClicked: preferencesModel.requestNewNote()
                }
            }
            PrefsRow {
                title: qsTr("显示所有便签")
                description: qsTr("显示桌面上的全部便签和便签库窗口。")
                PrefsButton {
                    objectName: "actionShowAllButton"
                    text: qsTr("显示")
                    tooltipText: qsTr("显示所有便签")
                    onClicked: preferencesModel.requestShowAll()
                }
            }
            PrefsRow {
                title: qsTr("隐藏所有便签")
                description: qsTr("隐藏桌面上的全部便签。")
                PrefsButton {
                    objectName: "actionHideAllButton"
                    text: qsTr("隐藏")
                    tooltipText: qsTr("隐藏所有便签")
                    onClicked: preferencesModel.requestHideAll()
                }
            }
            PrefsRow {
                title: qsTr("便签库")
                description: qsTr("浏览已归档的便签，按分类查看和管理。")
                PrefsButton {
                    objectName: "actionLibraryButton"
                    text: qsTr("打开便签库")
                    tooltipText: qsTr("打开便签库")
                    onClicked: preferencesModel.requestLibrary()
                }
            }
            PrefsRow {
                title: qsTr("回忆便签")
                description: qsTr("用自然语言提问，从便签记忆中查找并打开相关便签。")
                last: true
                PrefsButton {
                    objectName: "actionRecallButton"
                    text: qsTr("打开回忆")
                    tooltipText: qsTr("打开回忆便签")
                    onClicked: preferencesModel.requestRecall()
                }
            }
        }
    }
}
