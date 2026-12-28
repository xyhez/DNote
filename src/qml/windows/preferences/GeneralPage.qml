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
            text: qsTr("通用")
            color: "#F4F4F4"
            font.pixelSize: 24
            font.weight: Font.Bold
        }

        Item { width: 1; height: 4 }

        Text {
            text: qsTr("外观与行为")
            color: "#CFCFCF"
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }

        PrefsCard {
            width: content.width

            PrefsRow {
                title: qsTr("默认正文字体")
                description: qsTr("未单独设置字体的便签都会使用这个字体；默认使用内置的 JetBrains Mono。")
                Row {
                    width: implicitWidth
                    height: implicitHeight
                    spacing: 8

                    PrefsButton {
                        objectName: "resetFontButton"
                        text: qsTr("恢复内置字体")
                        flat: true
                        visible: preferencesModel.resetFontVisible
                        onClicked: preferencesModel.resetDefaultFont()
                    }
                    PrefsButton {
                        objectName: "defaultFontButton"
                        text: preferencesModel.defaultFontLabel
                        onClicked: preferencesModel.openFontPicker()
                    }
                }
            }

            PrefsRow {
                title: qsTr("拖到屏幕边缘时收纳便签")
                description: qsTr("把便签拖到屏幕左侧、右侧或顶部，便签会收纳成边缘标签；点击标签即可展开。")
                last: true
                PrefsToggle {
                    objectName: "dockAtEdgesCheckbox"
                    checked: preferencesModel.dockAtEdges
                    onClicked: preferencesModel.toggleDockAtEdges()
                }
            }
        }
    }
}
