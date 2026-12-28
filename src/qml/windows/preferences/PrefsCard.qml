import QtQuick

Rectangle {
    id: root
    objectName: "settingsCard"

    property real contentPadding: 4
    default property alias content: contentColumn.data

    radius: 12
    color: "#202020"
    border.color: "#16FFFFFF"
    border.width: 1
    implicitHeight: contentColumn.implicitHeight + contentPadding * 2
    height: implicitHeight

    Column {
        id: contentColumn
        x: 0
        y: root.contentPadding
        width: root.width
        spacing: 0
    }
}
