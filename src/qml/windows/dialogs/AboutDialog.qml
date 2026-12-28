import QtQuick
import DNote.Ui 1.0

Item {
    id: root
    width: 420
    height: 270
    objectName: "aboutDialog"
    focus: true

    Keys.onEscapePressed: (event) => {
        aboutModel.requestClose()
        event.accepted = true
    }

    GlassCard {
        anchors.fill: parent
        radius: 12
        paper: Theme.recallSurface
        borderColor: Theme.recallBorder
        shadowOpacity: 0.32
        shadowBlur: 0.72
        shadowVerticalOffset: 5
        contentMargin: 0

        Item {
            anchors.fill: parent
            anchors.leftMargin: 26
            anchors.rightMargin: 26
            anchors.topMargin: 20
            anchors.bottomMargin: 18

            Text {
                id: titleLabel
                objectName: "aboutTitle"
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                text: aboutModel.titleText
                color: Theme.recallInk
                font.pixelSize: 15
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }

            Text {
                id: headingLabel
                objectName: "aboutVersionText"
                anchors.top: titleLabel.bottom
                anchors.topMargin: 14
                anchors.left: parent.left
                anchors.right: parent.right
                text: aboutModel.headingText
                color: Theme.recallInk
                font.pixelSize: 20
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }

            Text {
                id: descriptionLabel
                objectName: "aboutDescriptionText"
                anchors.top: headingLabel.bottom
                anchors.topMargin: 8
                anchors.left: parent.left
                anchors.right: parent.right
                text: aboutModel.descriptionText
                color: Theme.recallSubInk
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }

            Text {
                id: dataLabel
                objectName: "aboutDataText"
                anchors.top: descriptionLabel.bottom
                anchors.topMargin: 6
                anchors.left: parent.left
                anchors.right: parent.right
                text: aboutModel.dataText
                color: Theme.recallHint
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }

            Rectangle {
                id: closeButton
                objectName: "aboutCloseButton"
                property string text: qsTr("关闭")
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                width: 74
                height: 30
                radius: 6
                color: closeArea.containsMouse ? Theme.actionGreenHover : Theme.actionGreen

                Text {
                    anchors.centerIn: parent
                    text: closeButton.text
                    color: "#FFFFFF"
                    font.pixelSize: 13
                }

                MouseArea {
                    id: closeArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: aboutModel.requestClose()
                }
            }
        }
    }
}
