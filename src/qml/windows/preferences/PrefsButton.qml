import QtQuick

Rectangle {
    id: root

    property string text: ""
    property string glyph: ""
    property string iconName: ""
    property color iconColor: "#B8B8B8"
    property int iconSize: 18
    property bool flat: false
    property bool selected: false
    property bool compact: false
    property bool accent: false
    property real minWidth: 0
    property string tooltipText: ""
    signal clicked()

    function click() {
        if (enabled)
            clicked()
    }

    implicitWidth: Math.max(minWidth,
                            Math.max(compact ? 34 : 64,
                                     label.implicitWidth + (compact ? 16 : 28)
                                         + (glyph.length > 0 ? 18 : 0)))
    implicitHeight: compact ? 30 : 34
    width: implicitWidth
    height: implicitHeight
    radius: 8
    opacity: enabled ? 1.0 : 0.55
    color: !enabled ? (flat ? "transparent" : "#222222")
         : (buttonMouse.pressed ? (flat ? "#24FFFFFF" : "#3F3F3F")
            : (buttonMouse.containsMouse ? (flat ? "#1AFFFFFF" : "#363636")
               : (selected ? "#1AFFFFFF" : (flat ? "transparent" : "#2B2B2B"))))
    border.width: flat ? 0 : 1
    border.color: enabled ? "#1FFFFFFF" : "#0DFFFFFF"

    PrefsIcon {
        objectName: "prefsButtonIcon"
        anchors.centerIn: parent
        visible: root.iconName.length > 0 && root.text.length === 0
        iconName: root.iconName
        color: !root.enabled ? "#6C6C6C" : root.iconColor
        size: root.iconSize
    }

    Text {
        id: label
        anchors.centerIn: parent
        visible: root.iconName.length === 0 || root.text.length > 0
        text: (root.glyph.length > 0 && root.text.length > 0
               ? root.glyph + "  " + root.text
               : (root.glyph.length > 0 ? root.glyph : root.text))
        color: !root.enabled ? "#6C6C6C"
             : (root.flat
                ? (root.accent
                   ? (buttonMouse.containsMouse ? "#A8D0B5" : "#8FBF9F")
                   : (buttonMouse.containsMouse ? "#EDEDED" : "#9A9A9A"))
                : "#F0F0F0")
        font.pixelSize: 12
        font.weight: root.selected ? Font.DemiBold : Font.Normal
        elide: Text.ElideRight
    }

    MouseArea {
        id: buttonMouse
        anchors.fill: parent
        enabled: root.enabled
        hoverEnabled: true
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: root.clicked()
    }

    Rectangle {
        id: tooltip
        visible: root.tooltipText.length > 0 && buttonMouse.containsMouse && root.enabled
        z: 200
        anchors.bottom: parent.top
        anchors.bottomMargin: 4
        anchors.horizontalCenter: parent.horizontalCenter
        width: tooltipLabel.implicitWidth + 16
        height: tooltipLabel.implicitHeight + 10
        radius: 6
        color: "#303030"
        border.color: "#33FFFFFF"
        border.width: 1
        Text {
            id: tooltipLabel
            anchors.centerIn: parent
            text: root.tooltipText
            color: "#F0F0F0"
            font.pixelSize: 11
        }
    }
}
