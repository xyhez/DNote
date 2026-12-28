import QtQuick
import DNote.Ui 1.0

Item {
    id: root
    objectName: "noteToolTip"

    property string text: ""
    property bool hovered: false
    property bool above: false
    property int delay: 450
    readonly property bool shown: tooltipBox.visible

    // Scene x/width of the owning window without importing QtQuick.Window;
    // used to keep the tooltip inside the window bounds.
    readonly property real sceneX: {
        var item = root
        var x = 0
        while (item && item.parent) {
            x += item.x
            item = item.parent
        }
        return x
    }

    readonly property real windowWidth: {
        var item = root
        var w = root.width
        while (item && item.parent) {
            item = item.parent
            if (item.width !== undefined && item.width > 0)
                w = item.width
        }
        return w
    }

    Timer {
        id: showTimer
        interval: root.delay
        repeat: false
        onTriggered: {
            if (root.hovered && root.text.length > 0)
                tooltipBox.visible = true
        }
    }

    onHoveredChanged: {
        if (!root.hovered) {
            showTimer.stop()
            tooltipBox.visible = false
        } else if (root.text.length > 0) {
            tooltipBox.visible = false
            showTimer.restart()
        }
    }

    onTextChanged: {
        if (!root.hovered)
            tooltipBox.visible = false
    }

    Rectangle {
        id: tooltipBox
        objectName: "noteToolTipBox"
        visible: false
        z: 1000
        x: {
            var desired = (root.width - width) / 2
            if (root.windowWidth <= 0)
                return desired
            var minX = 4 - root.sceneX
            var maxX = root.windowWidth - 4 - width - root.sceneX
            if (maxX < minX)
                return minX
            return Math.max(minX, Math.min(maxX, desired))
        }
        y: root.above ? -height - 4 : root.height + 4
        width: label.implicitWidth + 16
        height: 22
        radius: 5
        color: "#E62B2B2B"
        border.color: "#33FFFFFF"
        border.width: 1
        antialiasing: true

        Text {
            id: label
            anchors.centerIn: parent
            text: root.text
            color: "#FFFFFF"
            font.family: Theme.uiFont
            font.pixelSize: 10
        }
    }
}
