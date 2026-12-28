import QtQuick

Item {
    id: root
    objectName: "dockRail"
    width: 23
    height: 23

    property int edge: dockRailModel.edge
    property real expandProgress: dockRailModel.expandProgress
    property bool dragging: dockRailModel.dragging
    property real pointerX: 0
    property real pointerY: 0

    readonly property real hiddenOffsetX: edge === 1
        ? -width * (1.0 - expandProgress)
        : edge === 2
          ? width * (1.0 - expandProgress)
          : 0
    readonly property real hiddenOffsetY: edge === 3
        ? -height * (1.0 - expandProgress)
        : 0

    Item {
        id: slidingLayer
        objectName: "dockRailSlidingLayer"
        x: root.hiddenOffsetX
        y: root.hiddenOffsetY
        width: root.width
        height: root.height
        opacity: Math.min(1.0, 0.35 + 0.65 * root.expandProgress)

        DockCapsule {
            edge: root.edge
            anchors.fill: parent
        }

        Repeater {
            model: dockRailModel.tabs

            Rectangle {
                objectName: "dockTab" + index
                property string tabId: modelData.id
                property string tabTitle: modelData.title
                property color paperColor: modelData.paper
                property bool hovered: dockRailModel.hoverIndex === index

                x: modelData.x
                y: modelData.y
                width: modelData.width
                height: modelData.height
                radius: 6
                antialiasing: true
                color: Qt.rgba(paperColor.r, paperColor.g, paperColor.b,
                               hovered ? 1.0 : 225.0 / 255.0)
                border.color: "#28000000"
                border.width: hovered ? 1.4 : 1.0
            }
        }
    }

    MouseArea {
        id: railPointerArea
        objectName: "dockRailPointerArea"
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        hoverEnabled: true
        preventStealing: true

        function buttonCode(button) {
            return button === Qt.RightButton ? 2 : (button === Qt.LeftButton ? 1 : 0)
        }

        cursorShape: dockRailModel.tabAtPoint(root.pointerX, root.pointerY) >= 0
            ? Qt.PointingHandCursor
            : Qt.ArrowCursor

        onEntered: {
            root.pointerX = railPointerArea.mouseX
            root.pointerY = railPointerArea.mouseY
            dockRailModel.pointerMoved(railPointerArea.mouseX, railPointerArea.mouseY, 0)
        }

        onExited: {
            dockRailModel.pointerExited()
        }

        onPressed: (mouse) => {
            root.pointerX = mouse.x
            root.pointerY = mouse.y
            dockRailModel.pointerPressed(mouse.x, mouse.y, buttonCode(mouse.button))
            mouse.accepted = true
        }

        onPositionChanged: (mouse) => {
            root.pointerX = mouse.x
            root.pointerY = mouse.y
            dockRailModel.pointerMoved(mouse.x, mouse.y, mouse.buttons)
        }

        onReleased: (mouse) => {
            dockRailModel.pointerReleased(mouse.x, mouse.y, buttonCode(mouse.button))
            mouse.accepted = true
        }
    }
}
