import QtQuick

Rectangle {
    id: root

    property string text: ""
    property string iconName: ""
    property bool checked: false
    signal clicked()

    function click() {
        if (enabled)
            clicked()
    }

    implicitWidth: 190
    implicitHeight: 38
    width: parent ? parent.width : implicitWidth
    height: implicitHeight
    radius: 8
    color: !enabled ? "transparent"
         : (navMouse.pressed ? "#16FFFFFF"
            : (checked ? "#1AFFFFFF"
               : (navMouse.containsMouse ? "#0FFFFFFF" : "transparent")))

    PrefsIcon {
        objectName: "prefsNavIcon"
        anchors.left: parent.left
        anchors.leftMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        visible: root.iconName.length > 0
        iconName: root.iconName
        color: !root.enabled ? "#6C6C6C" : "#B8B8B8"
        size: 18
    }

    Text {
        anchors.left: parent.left
        anchors.leftMargin: root.iconName.length > 0 ? 34 : 12
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        text: root.text
        color: !root.enabled ? "#6C6C6C"
             : (root.checked ? "#FFFFFF"
                : (navMouse.containsMouse ? "#D6D6D6" : "#9C9C9C"))
        font.pixelSize: 13
        font.weight: root.checked ? Font.DemiBold : Font.Normal
        elide: Text.ElideRight
    }

    MouseArea {
        id: navMouse
        anchors.fill: parent
        enabled: root.enabled
        hoverEnabled: true
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: root.clicked()
    }
}
