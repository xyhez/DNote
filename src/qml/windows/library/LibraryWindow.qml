import QtQuick
import DNote.Ui 1.0

Item {
    id: windowRoot

    width: 880
    height: 620
    objectName: "libraryWindowRoot"

    readonly property bool embedded: false
    property var model: (typeof libraryModel !== "undefined" && libraryModel)
                        ? libraryModel
                        : null

    GlassCard {
        id: card
        objectName: "libraryCard"
        anchors.fill: parent
        anchors.margins: Theme.shadowMargin
        radius: Theme.radiusCard
        paper: Theme.recallSurface
        borderColor: Theme.recallBorder
        shadowOpacity: 0.32
        shadowBlur: 0.72
        shadowVerticalOffset: 5
        contentMargin: 0

        Item {
            id: header
            objectName: "libraryHeader"
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.topMargin: 18
            anchors.leftMargin: 30
            anchors.rightMargin: 30
            height: 46

            MouseArea {
                id: dragArea
                anchors.fill: parent
                cursorShape: Qt.OpenHandCursor
                onPressed: (mouse) => {
                    if (mouse.button === Qt.LeftButton && windowRoot.model)
                        windowRoot.model.startWindowMove()
                }
            }

            Rectangle {
                id: closeLight
                objectName: "libraryCloseButton"
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                width: 14
                height: 14
                radius: 7
                color: closeArea.containsMouse ? "#FF807A" : "#FF5F57"

                MouseArea {
                    id: closeArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (windowRoot.model)
                            windowRoot.model.requestClose()
                    }
                }
            }

            Rectangle {
                id: yellowLight
                anchors.left: closeLight.right
                anchors.leftMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                width: 14
                height: 14
                radius: 7
                color: "#FEBC2E"
            }

            Rectangle {
                id: greenLight
                anchors.left: yellowLight.right
                anchors.leftMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                width: 14
                height: 14
                radius: 7
                color: "#28C840"
            }

            Text {
                anchors.left: greenLight.right
                anchors.leftMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("便签库")
                color: "#2B2B2B"
                font.pixelSize: 13
                font.weight: Font.DemiBold
            }
        }

        LibraryPanel {
            id: panel
            anchors.top: header.bottom
            anchors.topMargin: 14
            anchors.left: parent.left
            anchors.leftMargin: 30
            anchors.right: parent.right
            anchors.rightMargin: 30
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 24
            model: windowRoot.model
            embedded: false
        }
    }
}
