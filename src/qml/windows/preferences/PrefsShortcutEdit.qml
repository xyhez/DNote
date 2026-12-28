import QtQuick

Rectangle {
    id: root

    property string text: ""
    property string placeholder: "点击后按下快捷键"
    signal commitRequested(string sequence)

    function commitSequence(sequence) {
        if (enabled)
            commitRequested(sequence)
    }

    function beginEdit() {
        if (enabled)
            forceActiveFocus()
    }

    function releaseFocus() {
        root.focus = false
    }

    onVisibleChanged: {
        if (!visible)
            root.focus = false
    }

    onEnabledChanged: {
        if (!enabled)
            root.focus = false
    }

    function isModifierKey(key) {
        return key === Qt.Key_Shift || key === Qt.Key_Control || key === Qt.Key_Alt
            || key === Qt.Key_Meta || key === Qt.Key_AltGr || key === Qt.Key_CapsLock
    }

    function keyText(key, text) {
        if (key >= Qt.Key_A && key <= Qt.Key_Z)
            return String.fromCharCode(key).toUpperCase()
        if (key >= Qt.Key_0 && key <= Qt.Key_9)
            return String.fromCharCode(key)
        if (key >= Qt.Key_F1 && key <= Qt.Key_F12)
            return "F" + String(key - Qt.Key_F1 + 1)
        if (key === Qt.Key_Return)
            return "Return"
        if (key === Qt.Key_Enter)
            return "Enter"
        if (key === Qt.Key_Space)
            return "Space"
        if (key === Qt.Key_Escape)
            return "Escape"
        if (key === Qt.Key_Backspace)
            return "Backspace"
        if (key === Qt.Key_Delete)
            return "Delete"
        if (key === Qt.Key_Left)
            return "Left"
        if (key === Qt.Key_Right)
            return "Right"
        if (key === Qt.Key_Up)
            return "Up"
        if (key === Qt.Key_Down)
            return "Down"
        if (key === Qt.Key_Home)
            return "Home"
        if (key === Qt.Key_End)
            return "End"
        if (key === Qt.Key_Insert)
            return "Insert"
        if (key === Qt.Key_Tab)
            return "Tab"
        if (key === Qt.Key_Period)
            return "."
        if (key === Qt.Key_Slash)
            return "/"
        if (key === Qt.Key_Comma)
            return ","
        if (key === Qt.Key_Semicolon)
            return ";"
        if (key === Qt.Key_BracketLeft)
            return "["
        if (key === Qt.Key_BracketRight)
            return "]"
        if (key === Qt.Key_Backslash)
            return "\\"
        if (key === Qt.Key_Minus)
            return "-"
        if (key === Qt.Key_Equal)
            return "="
        if (key === Qt.Key_Apostrophe)
            return "'"
        if (key === Qt.Key_QuoteLeft)
            return "`"
        if (text && text.length === 1) {
            const code = text.charCodeAt(0)
            if (code >= 32 && code < 127)
                return text
        }
        return ""
    }

    implicitWidth: 210
    implicitHeight: 34
    width: implicitWidth
    height: implicitHeight
    radius: 8
    color: enabled ? "#262626" : "#222222"
    border.width: 1
    border.color: enabled ? (activeFocus ? "#66FFFFFF" : "#1AFFFFFF")
                          : "#0DFFFFFF"

    Text {
        anchors.left: parent.left
        anchors.leftMargin: 10
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        text: root.text
        color: root.enabled ? "#EDEDED" : "#777777"
        font.pixelSize: 13
        elide: Text.ElideRight
    }

    Text {
        visible: root.text.length === 0 && !root.activeFocus
        anchors.left: parent.left
        anchors.leftMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        text: root.placeholder
        color: "#7A7A7A"
        font.pixelSize: 12
    }

    MouseArea {
        anchors.fill: parent
        enabled: root.enabled
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: root.beginEdit()
    }

    Keys.onPressed: (event) => {
        if (!root.activeFocus)
            return
        if (isModifierKey(event.key)) {
            event.accepted = true
            return
        }
        if ((event.key === Qt.Key_Backspace || event.key === Qt.Key_Delete)
            && event.modifiers === Qt.NoModifier) {
            root.commitRequested("")
            root.releaseFocus()
            event.accepted = true
            return
        }
        let modifiers = []
        if (event.modifiers & Qt.ControlModifier)
            modifiers.push("Ctrl")
        if (event.modifiers & Qt.AltModifier)
            modifiers.push("Alt")
        if (event.modifiers & Qt.ShiftModifier)
            modifiers.push("Shift")
        if (event.modifiers & Qt.MetaModifier)
            modifiers.push("Meta")
        const name = keyText(event.key, event.text)
        if (name.length === 0) {
            event.accepted = true
            return
        }
        modifiers.push(name)
        root.commitRequested(modifiers.join("+"))
        root.releaseFocus()
        event.accepted = true
    }
}
