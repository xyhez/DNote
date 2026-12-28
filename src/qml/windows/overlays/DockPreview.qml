import QtQuick
import DNote.Ui 1.0

Item {
    id: root
    objectName: "dockPreview"
    width: 208
    height: 58

    property real progress: dockPreviewModel.progress
    property int edge: dockPreviewModel.edge
    readonly property real revealFraction: edge === 1
        ? (0.45 + 0.55 * progress)
        : edge === 2
          ? (0.45 + 0.55 * progress)
          : edge === 3
            ? (0.44 + 0.56 * progress)
            : 1.0
    readonly property real revealWidth: width * revealFraction
    readonly property real clipX: edge === 2 ? width - revealWidth
        : edge === 3 ? (width - revealWidth) / 2
        : 0

    opacity: progress
    visible: progress > 0

    Item {
        id: revealClip
        objectName: "dockPreviewRevealClip"
        x: root.clipX
        y: 0
        width: root.revealWidth
        height: root.height
        clip: true

        Item {
            id: cardLayer
            x: -revealClip.x
            y: 0
            width: root.width
            height: root.height

            // Soft stacked drop shadow under the card (4 layers, alpha 12).
            Rectangle {
                x: 3.5
                y: 4.5
                width: 201
                height: 51
                radius: 10.5
                color: "#0C171B29"
            }
            Rectangle {
                x: 3.0
                y: 4.0
                width: 202
                height: 52
                radius: 11
                color: "#0C171B29"
            }
            Rectangle {
                x: 2.5
                y: 3.5
                width: 203
                height: 53
                radius: 11.5
                color: "#0C171B29"
            }
            Rectangle {
                x: 2.0
                y: 3.0
                width: 204
                height: 54
                radius: 12
                color: "#0C171B29"
            }

            Rectangle {
                id: card
                objectName: "dockPreviewCard"
                x: 4
                y: 3
                width: 200
                height: 50
                radius: 10
                antialiasing: true
                color: dockPreviewModel.cardColor
                border.color: "#29292D36"
                border.width: 1
            }

            Rectangle {
                id: strip
                objectName: "dockPreviewStrip"
                x: 14
                y: 17.5
                width: 4
                height: 21
                radius: 3
                antialiasing: true
                color: dockPreviewModel.paperColor
                border.color: "#15000000"
                border.width: 1
            }

            Text {
                id: previewText
                objectName: "dockPreviewText"
                x: 27
                y: 10
                width: 167
                height: 36
                text: dockPreviewModel.previewText
                textFormat: Text.PlainText
                color: "#292d36"
                font.family: Theme.uiFont
                font.pixelSize: 12
                lineHeight: 1.4
                lineHeightMode: Text.ProportionalHeight
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                maximumLineCount: 2
                elide: Text.ElideRight
                verticalAlignment: Text.AlignVCenter
                clip: true
            }
        }
    }
}
