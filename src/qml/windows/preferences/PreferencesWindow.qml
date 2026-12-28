import QtQuick
import DNote.Ui 1.0

Item {
    id: root
    objectName: "preferencesWindowRoot"

    width: 920
    height: 640
    focus: true

    GlassCard {
        id: featureCard
        objectName: "featureCard"
        anchors.fill: parent
        anchors.margins: 14
        radius: 16
        paper: "#181818"
        borderColor: "#303030"
        shadowOpacity: 0.45
        shadowBlur: 0.75
        shadowVerticalOffset: 8
        contentMargin: 0

        Rectangle {
            id: sidebar
            objectName: "featureSidebar"
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: 226
            radius: 16
            color: "#121212"

            Rectangle {
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: 16
                color: "#121212"
            }

            Item {
                id: header
                x: 16
                y: 18
                width: parent.width - 32
                height: 42

                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 6
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("功能中心")
                    color: "#FFFFFF"
                    font.pixelSize: 16
                    font.weight: Font.Bold
                }

                MouseArea {
                    anchors.fill: parent
                    anchors.rightMargin: 36
                    cursorShape: Qt.OpenHandCursor
                    onPressed: preferencesModel.startWindowMove()
                }

                PrefsButton {
                    objectName: "featureCloseButton"
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 28
                    height: 28
                    compact: true
                    flat: true
                    iconName: "x"
                    iconColor: "#A0A0A0"
                    iconSize: 16
                    tooltipText: qsTr("关闭")
                    onClicked: preferencesModel.requestClose()
                }
            }

            Column {
                id: navColumn
                x: 16
                y: 72
                width: 194
                spacing: 4

                PrefsNavButton {
                    objectName: "featureNavButton0"
                    text: qsTr("便签与操作")
                    iconName: "plus"
                    checked: preferencesModel.currentPage === 0
                    onClicked: preferencesModel.setCurrentPage(0)
                }
                PrefsNavButton {
                    objectName: "featureNavButton1"
                    text: qsTr("便签库")
                    iconName: "folder-open"
                    checked: preferencesModel.currentPage === 1
                    onClicked: preferencesModel.setCurrentPage(1)
                }
                PrefsNavButton {
                    objectName: "featureNavButton2"
                    text: qsTr("导入与导出")
                    iconName: "markdown"
                    checked: preferencesModel.currentPage === 2
                    onClicked: preferencesModel.setCurrentPage(2)
                }
                PrefsNavButton {
                    objectName: "featureNavButton3"
                    text: qsTr("通用")
                    iconName: "settings-2"
                    checked: preferencesModel.currentPage === 3
                    onClicked: preferencesModel.setCurrentPage(3)
                }
                PrefsNavButton {
                    objectName: "featureNavButton4"
                    text: qsTr("快捷键")
                    iconName: "keyboard"
                    checked: preferencesModel.currentPage === 4
                    onClicked: preferencesModel.setCurrentPage(4)
                }
                PrefsNavButton {
                    objectName: "featureNavButton5"
                    text: qsTr("数据")
                    iconName: "database"
                    checked: preferencesModel.currentPage === 5
                    onClicked: preferencesModel.setCurrentPage(5)
                }
                PrefsNavButton {
                    objectName: "featureNavButton6"
                    text: qsTr("AI 与记忆")
                    iconName: "sparkles"
                    checked: preferencesModel.currentPage === 6
                    onClicked: preferencesModel.setCurrentPage(6)
                }
                PrefsNavButton {
                    objectName: "featureNavButton7"
                    text: qsTr("云同步")
                    iconName: "cloud"
                    checked: preferencesModel.currentPage === 7
                    onClicked: preferencesModel.setCurrentPage(7)
                }
                PrefsNavButton {
                    objectName: "featureNavButton8"
                    text: qsTr("软件更新")
                    iconName: "rotate-ccw"
                    checked: preferencesModel.currentPage === 8
                    onClicked: preferencesModel.setCurrentPage(8)
                }
            }

            Item {
                id: sidebarFooter
                objectName: "sidebarFooter"
                anchors.left: parent.left
                anchors.leftMargin: 16
                anchors.right: parent.right
                anchors.rightMargin: 16
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 16
                height: 43

                Rectangle {
                    id: footerSeparator
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    height: 1
                    color: "#12FFFFFF"
                }

                Item {
                    id: footerRow
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: footerSeparator.bottom
                    anchors.topMargin: 10
                    anchors.bottom: parent.bottom

                    Column {
                        x: 6
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 1

                        Text {
                            text: qsTr("DNote")
                            color: "#F2F2F2"
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }

                        Text {
                            text: preferencesModel.appVersion
                            color: "#868686"
                            font.pixelSize: 11
                        }
                    }

                    PrefsButton {
                        objectName: "quitButton"
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        width: 32
                        height: 32
                        compact: true
                        flat: true
                        iconName: "power"
                        iconColor: "#B8B8B8"
                        iconSize: 18
                        tooltipText: qsTr("退出 DNote")
                        onClicked: preferencesModel.requestQuit()
                    }
                }
            }
        }

        Flickable {
            id: featureScroll
            objectName: "featureScroll"
            anchors.left: sidebar.right
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            clip: true
            contentWidth: width
            contentHeight: pagesColumn.implicitHeight
            boundsBehavior: Flickable.StopAtBounds

            Column {
                id: pagesColumn
                objectName: "featurePages"
                width: featureScroll.width
                spacing: 0

                readonly property int count: 9
                readonly property int currentIndex: preferencesModel.currentPage

                ActionsPage {
                    objectName: "actionsPage"
                    width: pagesColumn.width
                    visible: preferencesModel.currentPage === 0
                }
                LibraryPage {
                    width: pagesColumn.width
                    visible: preferencesModel.currentPage === 1
                }
                TransferPage {
                    objectName: "transferPage"
                    width: pagesColumn.width
                    visible: preferencesModel.currentPage === 2
                }
                GeneralPage {
                    objectName: "generalPage"
                    width: pagesColumn.width
                    visible: preferencesModel.currentPage === 3
                }
                ShortcutsPage {
                    objectName: "shortcutsPage"
                    width: pagesColumn.width
                    visible: preferencesModel.currentPage === 4
                }
                DataPage {
                    objectName: "dataPage"
                    width: pagesColumn.width
                    visible: preferencesModel.currentPage === 5
                }
                AiPage {
                    objectName: "aiPage"
                    width: pagesColumn.width
                    visible: preferencesModel.currentPage === 6
                }
                CloudPage {
                    objectName: "cloudPage"
                    width: pagesColumn.width
                    visible: preferencesModel.currentPage === 7
                }
                UpdatePage {
                    objectName: "updatePage"
                    width: pagesColumn.width
                    visible: preferencesModel.currentPage === 8
                }
            }
        }
    }

    Rectangle {
        id: shortcutHint
        z: 6000
        visible: preferencesModel.shortcutHint.length > 0
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 26
        width: shortcutHintText.implicitWidth + 24
        height: shortcutHintText.implicitHeight + 14
        radius: 8
        color: "#333333"
        border.color: "#33FFFFFF"
        border.width: 1

        Text {
            id: shortcutHintText
            objectName: "shortcutHintLabel"
            anchors.centerIn: parent
            visible: preferencesModel.shortcutHint.length > 0
            text: preferencesModel.shortcutHint
            color: "#F4F4F4"
            font.pixelSize: 12
        }
    }

    Item {
        id: comboPopupOverlay
        objectName: "comboPopupOverlay"
        z: 8000
        visible: preferencesModel.openComboId.length > 0
        anchors.fill: parent

        MouseArea {
            id: comboPopupDismissArea
            objectName: "comboPopupDismissArea"
            anchors.fill: parent
            onClicked: preferencesModel.closeComboPopup()
        }

        Rectangle {
            id: comboPopup
            objectName: "comboPopup"
            readonly property int visibleRows: Math.min(preferencesModel.comboPopupItems.length, 6)
            width: preferencesModel.comboPopupWidth
            height: visibleRows * 30 + 8
            x: Math.max(8, Math.min(preferencesModel.comboPopupX, parent.width - width - 8))
            y: Math.max(8, Math.min(preferencesModel.comboPopupY, parent.height - height - 8))
            radius: 8
            color: "#262626"
            border.color: "#33FFFFFF"
            border.width: 1

            ListView {
                id: comboPopupList
                objectName: "comboPopupList"
                anchors.fill: parent
                anchors.margins: 4
                clip: true
                model: preferencesModel.comboPopupItems
                spacing: 0
                boundsBehavior: Flickable.StopAtBounds
                interactive: true

                delegate: Rectangle {
                    id: optionRow
                    objectName: "comboPopupOption"
                    width: comboPopupList.width
                    height: 30
                    radius: 5
                    color: index === preferencesModel.comboPopupIndex
                           ? "#2E8FBF9F"
                           : (optionMouse.containsMouse ? "#1FFFFFFF" : "transparent")

                    readonly property int optionIndex: index
                    readonly property string optionId: modelData && modelData.id !== undefined
                                                      ? String(modelData.id) : ""

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        anchors.right: parent.right
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData && modelData.label !== undefined
                              ? String(modelData.label) : ""
                        color: index === preferencesModel.comboPopupIndex
                               ? "#8FBF9F" : "#EDEDED"
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }

                    MouseArea {
                        id: optionMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: preferencesModel.chooseComboPopupItem(optionRow.optionIndex)
                    }
                }
            }
        }
    }

    Rectangle {
        id: fontPicker
        objectName: "fontPicker"
        z: 7000
        visible: preferencesModel.fontPickerVisible
        anchors.fill: parent
        color: "#99000000"

        MouseArea {
            anchors.fill: parent
        }

        Rectangle {
            anchors.centerIn: parent
            width: 430
            height: 380
            radius: 14
            color: "#1E1E1E"
            border.color: "#33FFFFFF"
            border.width: 1

            Text {
                x: 20
                y: 16
                width: parent.width - 40 - fontPickerCancelButton.width - 12
                text: qsTr("默认正文字体")
                color: "#F4F4F4"
                font.pixelSize: 15
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }

            PrefsButton {
                id: fontPickerCancelButton
                objectName: "fontPickerCancelButton"
                anchors.right: parent.right
                anchors.rightMargin: 16
                anchors.top: parent.top
                anchors.topMargin: 12
                compact: true
                flat: true
                text: qsTr("取消")
                onClicked: preferencesModel.closeFontPicker()
            }

            Flickable {
                id: fontListFlick
                objectName: "fontPickerList"
                x: 20
                y: 56
                width: parent.width - 40
                height: parent.height - 56 - 20
                clip: true
                contentWidth: width
                contentHeight: fontListColumn.implicitHeight
                boundsBehavior: Flickable.StopAtBounds

                Column {
                    id: fontListColumn
                    width: fontListFlick.width
                    spacing: 0

                    Repeater {
                        model: preferencesModel.fontFamilies

                        delegate: Rectangle {
                            id: fontRow
                            width: fontListColumn.width
                            height: 32
                            radius: 6
                            color: preferencesModel.defaultFontFamily === modelData
                                   ? "#2E8FBF9F"
                                   : (fontRowMouse.containsMouse ? "#14FFFFFF" : "transparent")

                            Text {
                                anchors.left: parent.left
                                anchors.leftMargin: 10
                                anchors.right: parent.right
                                anchors.rightMargin: 10
                                anchors.verticalCenter: parent.verticalCenter
                                text: modelData
                                color: preferencesModel.defaultFontFamily === modelData
                                       ? "#8FBF9F" : "#E8E8E8"
                                font.pixelSize: 13
                                elide: Text.ElideRight
                            }

                            MouseArea {
                                id: fontRowMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: preferencesModel.chooseDefaultFont(modelData)
                            }
                        }
                    }
                }
            }
        }
    }
}
