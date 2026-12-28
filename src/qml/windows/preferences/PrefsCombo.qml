import QtQuick

Rectangle {
    id: root

    property var items: []
    property int currentIndex: -1
    property string placeholder: "请选择"
    readonly property int count: items ? items.length : 0
    readonly property string currentLabel: {
        if (currentIndex >= 0 && items && currentIndex < items.length) {
            const item = items[currentIndex]
            if (item && item.label !== undefined)
                return String(item.label)
        }
        return ""
    }
    readonly property string currentValue: {
        if (currentIndex >= 0 && items && currentIndex < items.length) {
            const item = items[currentIndex]
            if (item && item.id !== undefined)
                return String(item.id)
        }
        return ""
    }

    signal openRequested(string comboId, real x, real y, real width)

    function openPopup() {
        if (!enabled || count === 0)
            return
        const pos = root.mapToItem(null, 0, root.height + 4)
        openRequested(root.objectName, pos.x, pos.y, root.width)
    }

    function click() {
        openPopup()
    }

    onEnabledChanged: {
        if (!enabled && typeof preferencesModel !== "undefined")
            preferencesModel.closeComboPopupFor(objectName)
    }

    implicitWidth: 260
    implicitHeight: 34
    width: implicitWidth
    height: implicitHeight
    radius: 8
    color: enabled ? "#262626" : "#222222"
    border.width: 1
    border.color: enabled ? "#1AFFFFFF" : "#0DFFFFFF"

    Text {
        id: valueLabel
        anchors.left: parent.left
        anchors.leftMargin: 10
        anchors.right: arrowLabel.left
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        text: root.currentLabel.length > 0 ? root.currentLabel : root.placeholder
        color: !root.enabled ? "#777777"
             : (root.currentLabel.length > 0 ? "#EDEDED" : "#8A8A8A")
        font.pixelSize: 13
        elide: Text.ElideRight
    }

    Text {
        id: arrowLabel
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        text: "v"
        color: root.enabled ? "#9A9A9A" : "#666666"
        font.pixelSize: 11
    }

    MouseArea {
        id: comboMouse
        anchors.fill: parent
        enabled: root.enabled
        hoverEnabled: true
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: root.openPopup()
    }
}
