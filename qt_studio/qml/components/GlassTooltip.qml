import QtQuick
import LullStudio 1.0

/* Refined 144 Hz Warm Optical Liquid Glass hover tooltip with champagne shortcut keycap.
   Glides smoothly between adjacent controls without flicker and clamps cleanly to window bounds. */
Item {
    id: tip

    required property var blurSource
    required property var sharpSource
    required property real sceneWidth
    required property real sceneHeight
    property bool reducedTransparency: false

    property bool shown: false
    property string label: ""
    property string shortcut: ""
    property real anchorCenterX: sceneWidth * 0.5
    property real anchorY: sceneHeight - 80
    property string placement: "above" /* "above" | "below" */

    readonly property real targetW: tipRow.implicitWidth + 24
    readonly property real clampedX: Math.max(14, Math.min(sceneWidth - targetW - 14, Math.round(anchorCenterX - targetW * 0.5)))

    SpringValue {
        id: showSpring
        target: (tip.shown && tip.label.length > 0) ? 1.0 : 0.0
        stiffness: tip.shown ? 520 : 620
        dampingRatio: 0.86
    }

    SpringValue {
        id: glideX
        stiffness: 560
        dampingRatio: 0.85
    }

    function snapPosition() {
        glideX.snapTo(clampedX)
    }

    onClampedXChanged: {
        if (showSpring.value < 0.08) glideX.snapTo(clampedX)
        else glideX.target = clampedX
    }

    onShownChanged: {
        if (shown && showSpring.value < 0.08) {
            glideX.snapTo(clampedX)
        }
    }

    readonly property real t: Math.max(0.0, Math.min(1.0, showSpring.value))
    readonly property real baseY: placement === "below" ? (anchorY + 10) : (anchorY - height - 10)
    readonly property real slideY: placement === "below" ? -(1.0 - t) * 6.0 : (1.0 - t) * 6.0

    width: targetW
    height: 32
    x: Math.round(glideX.value)
    y: Math.round(baseY + slideY)
    scale: 0.96 + 0.04 * t
    opacity: Math.max(0.0, Math.min(1.0, t * 1.25))
    visible: showSpring.value > 0.01 && label.length > 0

    LiquidGlass {
        anchors.fill: parent
        blurSource: tip.blurSource
        sharpSource: tip.sharpSource
        sceneWidth: tip.sceneWidth
        sceneHeight: tip.sceneHeight
        originX: tip.x
        originY: tip.y
        glassRadius: 16
        shadowPad: 28
        tintColor: Qt.rgba(0.055, 0.068, 0.098, 0.78)
        borderColor: Qt.rgba(1.0, 0.97, 0.91, 0.24)
        refractStrength: 3.2
        shadowStrength: 0.74
        reducedTransparency: tip.reducedTransparency
    }

    Row {
        id: tipRow
        anchors.centerIn: parent
        spacing: 8

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: tip.label
            color: "#FFFBF2"
            font.pixelSize: 12
            font.weight: Font.Medium
            renderType: Text.NativeRendering
        }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            visible: tip.shortcut.length > 0
            implicitWidth: keyLbl.implicitWidth + 11
            implicitHeight: 20
            radius: 6
            color: Qt.rgba(0.965, 0.808, 0.569, 0.16)
            border.width: 1
            border.color: Qt.rgba(0.965, 0.808, 0.569, 0.38)

            Text {
                id: keyLbl
                anchors.centerIn: parent
                text: tip.shortcut
                color: "#F6CE91"
                font.family: "JetBrains Mono, monospace"
                font.pixelSize: 10
                font.weight: Font.Bold
                renderType: Text.NativeRendering
            }
        }
    }
}
