import QtQuick

Item {
    id: root
    objectName: "dockRailCapsule"
    property int edge: 0

    readonly property real frameWidth: Math.max(0, width - 1)
    readonly property real frameHeight: Math.max(0, height - 1)

    // Cool luminous liquid-glass body.
    Rectangle {
        objectName: "dockRailGlassBody"
        anchors.fill: parent
        anchors.margins: 0.5
        radius: 8
        antialiasing: true
        gradient: Gradient {
            orientation: Gradient.Vertical
            GradientStop { position: 0.0; color: "#BAFFFFFF" }
            GradientStop { position: 0.30; color: "#88F6FBFF" }
            GradientStop { position: 0.65; color: "#68E1EEFC" }
            GradientStop { position: 1.0; color: "#84C6DBF4" }
        }
    }

    // Leading highlight bloom toward the top-left corner.
    Rectangle {
        anchors.fill: parent
        anchors.margins: 0.5
        radius: 8
        antialiasing: true
        gradient: Gradient {
            orientation: Gradient.Vertical
            GradientStop { position: 0.0; color: "#1EFFFFFF" }
            GradientStop { position: 0.36; color: "#00FFFFFF" }
            GradientStop { position: 0.72; color: "#00000000" }
            GradientStop { position: 1.0; color: "#20B2D7FF" }
        }
    }

    // Cool outer edge gives the glass definition even on bright wallpapers.
    Rectangle {
        objectName: "dockRailGlassOuterEdge"
        anchors.fill: parent
        anchors.margins: 0.5
        radius: 8
        antialiasing: true
        color: "transparent"
        border.color: "#402D3F58"
        border.width: 1
    }

    // Bright inner rim.
    Rectangle {
        objectName: "dockRailGlassInnerRim"
        anchors.fill: parent
        anchors.margins: 1.4
        radius: 7.1
        antialiasing: true
        color: "transparent"
        border.color: "#D9FFFFFF"
        border.width: 1.1
    }

    // Faint inner shade along the trailing edge adds glass thickness.
    Rectangle {
        anchors.fill: parent
        anchors.margins: 2.1
        radius: 6.4
        antialiasing: true
        color: "transparent"
        border.color: "#29233758"
        border.width: 1
    }

    // A narrow specular streak runs along the leading long edge, fading at
    // both ends so the glass never looks like a flat outline.
    Rectangle {
        objectName: "dockRailGlassStreak"
        x: root.edge === 3 ? 7.5 : 2.5
        y: root.edge === 3 ? 2.5 : 7.5
        width: root.edge === 3 ? Math.max(0, root.frameWidth - 14) : 1.6
        height: root.edge === 3 ? 1.6 : Math.max(0, root.frameHeight - 14)
        radius: 0.8
        antialiasing: true
        gradient: Gradient {
            orientation: root.edge === 3 ? Gradient.Horizontal : Gradient.Vertical
            GradientStop { position: 0.0; color: "#00FFFFFF" }
            GradientStop { position: 0.25; color: "#AAFFFFFF" }
            GradientStop { position: 0.75; color: "#AAFFFFFF" }
            GradientStop { position: 1.0; color: "#00FFFFFF" }
        }
    }
}
