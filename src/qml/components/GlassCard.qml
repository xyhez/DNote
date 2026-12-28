import QtQuick
import QtQuick.Effects
import DNote.Ui 1.0

Item {
    id: root

    property real radius: Theme.radiusCard
    property color paper: Theme.paper
    property color borderColor: Theme.cardBorder
    property real contentMargin: Theme.spacingL
    property real shadowOpacity: 0.8
    property real shadowBlur: 0.9
    property real shadowVerticalOffset: 10
    default property alias content: contentLayer.data

    Rectangle {
        id: cardSource
        anchors.fill: parent
        radius: root.radius
        color: root.paper
        border.color: root.borderColor
        border.width: 1
        antialiasing: true
        visible: false
    }

    MultiEffect {
        anchors.fill: parent
        source: cardSource
        shadowEnabled: true
        shadowColor: Theme.shadow
        shadowBlur: root.shadowBlur
        shadowVerticalOffset: root.shadowVerticalOffset
        shadowHorizontalOffset: 0
        shadowOpacity: root.shadowOpacity
        blurEnabled: false
    }

    Rectangle {
        anchors.fill: parent
        radius: root.radius
        antialiasing: true
        border.color: "#33FFFFFF"
        border.width: 1
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#20FFFFFF" }
            GradientStop { position: 0.45; color: "#00FFFFFF" }
            GradientStop { position: 1.0; color: "#10000000" }
        }
        opacity: 0.55
    }

    Item {
        id: contentLayer
        anchors.fill: parent
        anchors.margins: root.contentMargin
    }
}
