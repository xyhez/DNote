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
            text: qsTr("AI 与记忆")
            color: "#F4F4F4"
            font.pixelSize: 24
            font.weight: Font.Bold
        }

        Item { width: 1; height: 4 }

        Text {
            text: qsTr("OpenCode 模型")
            color: "#CFCFCF"
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }

        PrefsCard {
            width: content.width

            PrefsRow {
                title: qsTr("OpenCode 提供方")
                description: qsTr("只读读取 OpenCode 配置中的 OpenAI 兼容提供方。")
                PrefsCombo {
                    objectName: "aiProviderCombo"
                    items: preferencesModel.aiProviderItems
                    currentIndex: preferencesModel.aiProviderIndex
                    enabled: preferencesModel.aiProviderEnabled
                    onOpenRequested: (comboId, x, y, width) => {
                        preferencesModel.openComboPopup(comboId, x, y, width)
                    }
                }
            }
            PrefsRow {
                title: qsTr("模型")
                description: qsTr("切换后立即保存所选 provider/model。")
                PrefsCombo {
                    objectName: "aiModelCombo"
                    items: preferencesModel.aiModelItems
                    currentIndex: preferencesModel.aiModelIndex
                    enabled: preferencesModel.aiModelEnabled
                    onOpenRequested: (comboId, x, y, width) => {
                        preferencesModel.openComboPopup(comboId, x, y, width)
                    }
                }
            }

            Item {
                width: parent.width
                height: aiStatusLabel.implicitHeight + 20

                Text {
                    id: aiStatusLabel
                    objectName: "aiStatusLabel"
                    x: 20
                    y: 6
                    width: parent.width - 40
                    text: preferencesModel.aiStatusMessage
                    color: "#989898"
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }
            }
        }

        Text {
            text: qsTr("划词快捷键（仅当前激活便签）")
            color: "#CFCFCF"
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }

        PrefsCard {
            width: content.width

            PrefsRow {
                title: qsTr("翻译选中文本")
                description: qsTr("在当前激活的便签中触发翻译。")
                PrefsShortcutEdit {
                    objectName: "aiTranslateShortcutEdit"
                    text: preferencesModel.aiTranslateShortcut
                    onCommitRequested: (sequence) => preferencesModel.commitShortcut("aiTranslate", sequence)
                }
            }
            PrefsRow {
                title: qsTr("翻译讲解选中文本")
                description: qsTr("在当前激活的便签中触发讲解。")
                PrefsShortcutEdit {
                    objectName: "aiExplainShortcutEdit"
                    text: preferencesModel.aiExplainShortcut
                    onCommitRequested: (sequence) => preferencesModel.commitShortcut("aiExplain", sequence)
                }
            }

            Item {
                width: parent.width
                height: aiHint.implicitHeight + 14

                Text {
                    id: aiHint
                    x: 20
                    y: 0
                    width: parent.width - 40
                    text: qsTr("选中文本后按快捷键触发；快捷键只在当前激活的便签窗口生效。API Key 实时从 OpenCode 配置读取，不写入 DNote 配置。")
                    color: "#989898"
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }
            }
        }

        Text {
            text: qsTr("便签记忆")
            color: "#CFCFCF"
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }

        PrefsCard {
            width: content.width

            PrefsRow {
                title: qsTr("自动整理便签记忆")
                description: qsTr("Ctrl+S 或启动时静默抽取，正文会发送给所选 AI 模型。")
                PrefsToggle {
                    objectName: "memoryEnabledCheckbox"
                    checked: preferencesModel.memoryEnabled
                    onClicked: preferencesModel.toggleMemory()
                }
            }

            Item {
                width: parent.width
                height: Math.max(memoryStatusLabel.implicitHeight, organizeMemoryButton.height) + 24

                Text {
                    id: memoryStatusLabel
                    objectName: "memoryStatusLabel"
                    x: 20
                    width: parent.width - 40 - organizeMemoryButton.width - 12
                    anchors.verticalCenter: parent.verticalCenter
                    text: preferencesModel.memoryStatusText
                    color: "#989898"
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }

                PrefsButton {
                    id: organizeMemoryButton
                    objectName: "organizeMemoryButton"
                    anchors.right: parent.right
                    anchors.rightMargin: 20
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("立即整理")
                    enabled: preferencesModel.memoryEnabled
                    onClicked: preferencesModel.organizeMemory()
                }
            }
        }
    }
}
