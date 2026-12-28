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
            text: qsTr("导入与导出")
            color: "#F4F4F4"
            font.pixelSize: 24
            font.weight: Font.Bold
        }

        Item { width: 1; height: 4 }

        Text {
            text: qsTr("Markdown 转换")
            color: "#CFCFCF"
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }

        PrefsCard {
            width: content.width

            PrefsRow {
                title: qsTr("导入 Markdown")
                description: qsTr("选择一个或多个 .md 文件，导入为桌面便签。")
                PrefsButton {
                    objectName: "actionImportMarkdownButton"
                    text: qsTr("选择文件")
                    onClicked: preferencesModel.requestImportMarkdown()
                }
            }
            PrefsRow {
                title: qsTr("导入文件夹到便签库")
                description: qsTr("把文件夹及其子文件夹内的 Markdown 批量导入便签库。")
                PrefsButton {
                    objectName: "actionImportFolderButton"
                    text: qsTr("选择文件夹")
                    onClicked: preferencesModel.requestImportLibraryFolder()
                }
            }
            PrefsRow {
                title: qsTr("导出 Markdown")
                description: qsTr("选择要导出的便签和目标文件夹，保存为 Markdown。")
                last: true
                PrefsButton {
                    objectName: "actionExportMarkdownButton"
                    text: qsTr("导出")
                    onClicked: preferencesModel.requestExportMarkdown()
                }
            }
        }
    }
}
