import QtQuick
import QtQuick.Layouts
import QtQuick.Effects
import DNote.Ui 1.0

Window {
    id: window

    width: 420
    height: 520
    visible: false
    color: "transparent"
    flags: Qt.Window | Qt.FramelessWindowHint
    title: qsTr("DNote QML Phase 0 Probe")
    property bool animationsEnabled: true

    Item {
        id: stage
        anchors.fill: parent

        Item {
            id: glowLayer
            width: 176
            height: 176
            anchors.centerIn: parent
            anchors.verticalCenterOffset: -8
            opacity: 0.40

            Rectangle {
                id: glowSource
                anchors.fill: parent
                radius: width / 2
                color: Theme.accentWarm
                visible: false
            }

            MultiEffect {
                anchors.fill: parent
                source: glowSource
                blurEnabled: true
                blur: 1.0
                blurMax: 48
                saturation: 0.35
            }

            SequentialAnimation on opacity {
                running: window.animationsEnabled
                loops: Animation.Infinite
                NumberAnimation {
                    from: 0.28
                    to: 0.54
                    duration: Theme.motionSlow
                    easing.type: Theme.easeInOut
                }
                NumberAnimation {
                    from: 0.54
                    to: 0.28
                    duration: Theme.motionSlow
                    easing.type: Theme.easeInOut
                }
            }
        }

        GlassCard {
            id: card
            anchors.fill: parent
            anchors.margins: Theme.shadowMargin

            ColumnLayout {
                anchors.fill: parent
                spacing: Theme.spacingM

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacingS

                    Row {
                        spacing: 3
                        Repeater {
                            model: 2
                            Column {
                                spacing: 3
                                Repeater {
                                    model: 3
                                    Rectangle {
                                        width: 4
                                        height: 4
                                        radius: 2
                                        color: Theme.mutedInk
                                        opacity: 0.55
                                    }
                                }
                            }
                        }
                    }

                    Text {
                        text: "DNote"
                        color: Theme.ink
                        font.family: Theme.uiFont
                        font.pixelSize: 18
                        font.bold: true
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        height: 1
                        color: Theme.hairline
                    }

                    Rectangle {
                        width: 58
                        height: 24
                        radius: Theme.radiusChip
                        color: Theme.accentWarm
                        opacity: 0.85

                        Text {
                            anchors.centerIn: parent
                            text: "QML"
                            color: Theme.ink
                            font.family: Theme.uiFont
                            font.pixelSize: 10
                            font.bold: true
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: qsTr("全量 UI 重写 · Phase 0 探针")
                    color: Theme.mutedInk
                    font.family: Theme.uiFont
                    font.pixelSize: 12
                }

                Rectangle {
                    Layout.fillWidth: true
                    height: 1
                    color: Theme.hairline
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    Rectangle {
                        id: fluidOrb
                        width: 104
                        height: 104
                        radius: width / 2
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.verticalCenter: parent.verticalCenter
                        gradient: Gradient {
                            GradientStop { position: 0.0; color: "#CC7CB7FF" }
                            GradientStop { position: 0.55; color: "#99BFEFD8" }
                            GradientStop { position: 1.0; color: "#CCFFD36E" }
                        }

                        SequentialAnimation on scale {
                            running: window.animationsEnabled
                            loops: Animation.Infinite
                            NumberAnimation {
                                from: 0.94
                                to: 1.08
                                duration: 900
                                easing.type: Theme.easeInOut
                            }
                            NumberAnimation {
                                from: 1.08
                                to: 0.94
                                duration: 900
                                easing.type: Theme.easeInOut
                            }
                        }
                    }

                    Rectangle {
                        anchors.centerIn: parent
                        width: 230
                        height: 48
                        radius: Theme.radiusChip
                        color: "#66FFFFFF"
                        border.color: Theme.glassEdge
                        border.width: 1

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 16
                            anchors.rightMargin: 16
                            spacing: Theme.spacingS

                            Rectangle {
                                width: 4
                                height: 20
                                radius: 2
                                color: Theme.accent
                            }

                            Text {
                                Layout.fillWidth: true
                                text: qsTr("玻璃 · 模糊 · 动效")
                                color: Theme.ink
                                font.family: Theme.uiFont
                                font.pixelSize: 13
                            }

                            Text {
                                text: "01"
                                color: Theme.mutedInk
                                font.family: Theme.uiFont
                                font.pixelSize: 11
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacingS

                    Repeater {
                        model: [qsTr("Glass"), qsTr("Blur"), qsTr("Motion")]

                        Rectangle {
                            Layout.fillWidth: true
                            height: 28
                            radius: Theme.radiusChip
                            color: "#12FFFFFF"
                            border.color: Theme.glassEdge
                            border.width: 1

                            Text {
                                anchors.centerIn: parent
                                text: modelData
                                color: Theme.ink
                                font.family: Theme.uiFont
                                font.pixelSize: 10
                            }
                        }
                    }
                }
            }
        }
    }
}
