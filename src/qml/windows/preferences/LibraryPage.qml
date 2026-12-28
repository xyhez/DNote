import QtQuick
import DNote.Ui.Library 1.0

Item {
    id: root
    objectName: "embeddedLibrary"

    implicitHeight: content.implicitHeight + 54
    height: implicitHeight

    Column {
        id: content
        x: 34
        y: 26
        width: root.width - 64
        spacing: 12

        Text {
            text: qsTr("便签库")
            color: "#F4F4F4"
            font.pixelSize: 24
            font.weight: Font.Bold
        }

        LibraryPanel {
            id: libraryPanel
            width: content.width
            height: 420
            embedded: true
            model: libraryModel
        }
    }
}
