import QtQuick

Item {
    id: root

    property string iconName: ""
    property color color: "#B8B8B8"
    property int size: 18

    implicitWidth: size
    implicitHeight: size
    width: size
    height: size

    readonly property string colorKey: channel(color.r) + channel(color.g)
                                       + channel(color.b)

    function channel(value) {
        var text = Math.round(Math.max(0, Math.min(1, value)) * 255)
                .toString(16)
        return text.length < 2 ? "0" + text : text
    }

    Image {
        objectName: "prefsIconImage"
        anchors.fill: parent
        source: root.iconName.length > 0
                ? "image://noteicon/" + root.colorKey + "/" + root.iconName
                : ""
        sourceSize.width: root.size * 2
        sourceSize.height: root.size * 2
        fillMode: Image.PreserveAspectFit
        smooth: true
        cache: true
    }
}
