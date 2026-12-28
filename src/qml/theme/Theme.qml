pragma Singleton
import QtQuick

QtObject {
    readonly property color paper: "#FFFDF7"
    readonly property color panel: "#FFFFFF"
    readonly property color ink: "#2B2620"
    readonly property color mutedInk: "#82796B"
    readonly property color accent: "#7CB7FF"
    readonly property color accentWarm: "#FFD36E"
    readonly property color mint: "#BFEFD8"
    readonly property color cardBorder: "#24000000"
    readonly property color shadow: "#4D2A2118"
    readonly property color hairline: "#17000000"
    readonly property color glassHighlight: "#66FFFFFF"
    readonly property color glassEdge: "#807A9BBB"

    readonly property color recallSurface: "#FDFDFC"
    readonly property color recallInk: "#2B2B2B"
    readonly property color recallSubInk: "#6A6A6A"
    readonly property color recallHint: "#7A7A7A"
    readonly property color recallCard: "#F6F6F3"
    readonly property color recallBorder: "#3C000000"
    readonly property color inputBorder: "#1A000000"
    readonly property color actionGreen: "#3F7D5A"
    readonly property color actionGreenHover: "#356C4D"
    readonly property color actionGreenDisabled: "#B9C9BF"

    readonly property int radiusCard: 18
    readonly property int radiusRecall: 14
    readonly property int radiusChip: 999
    readonly property int recallWidth: 580
    readonly property int recallHeight: 520
    readonly property int spacingS: 8
    readonly property int spacingM: 12
    readonly property int spacingL: 18
    readonly property int shadowMargin: 18

    readonly property int motionFast: 140
    readonly property int motionBase: 220
    readonly property int motionSlow: 1100
    readonly property var easeOut: Easing.OutCubic
    readonly property var easeInOut: Easing.InOutCubic

    readonly property string uiFont: "JetBrains Mono"
}
