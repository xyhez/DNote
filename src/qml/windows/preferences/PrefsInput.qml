import QtQuick

Rectangle {
    id: root

    property string text: ""
    property string placeholder: ""
    property bool passwordMode: false
    property bool readOnly: false
    readonly property int echoMode: passwordMode ? 2 : 0
    signal edited(string value)

    implicitWidth: 280
    implicitHeight: 34
    width: implicitWidth
    height: implicitHeight
    radius: 8
    color: enabled ? "#262626" : "#222222"
    border.width: 1
    border.color: enabled ? (input.activeFocus ? "#66FFFFFF" : "#1AFFFFFF")
                          : "#0DFFFFFF"

    onTextChanged: {
        if (input.text !== text)
            input.text = text
    }

    TextInput {
        id: input
        objectName: root.objectName.length > 0 ? root.objectName + "_textInput" : ""
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        verticalAlignment: TextInput.AlignVCenter
        color: root.enabled ? "#EDEDED" : "#777777"
        selectionColor: "#3A3A3A"
        selectedTextColor: "#FFFFFF"
        font.pixelSize: 13
        clip: true
        selectByMouse: true
        enabled: root.enabled && !root.readOnly
        echoMode: root.passwordMode ? TextInput.Password : TextInput.Normal
        text: root.text
        onTextEdited: root.edited(text)
    }

    Text {
        id: placeholderText
        anchors.left: input.left
        anchors.right: input.right
        anchors.verticalCenter: parent.verticalCenter
        visible: input.text.length === 0
        text: root.placeholder
        color: "#7E7E7E"
        font.pixelSize: 13
        elide: Text.ElideRight
    }
}
