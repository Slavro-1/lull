import QtQuick
import QtQuick.Layouts
import LullStudio 1.0
import "../components"

/* Warm Optical Liquid Glass World Lab (L):
   Live GPU pass timings, shader reload, fresh seed, A/B split-screen, and 4K/MP4 export. */
Item {
    id: sheet

    required property var blurSource
    required property var sharpSource
    required property real sceneWidth
    required property real sceneHeight
    property bool isOpen: false
    property bool reducedTransparency: false
    property bool hovered: false

    property bool splitEnabled: false
    property real splitX: 0.5

    SpringValue {
        id: openSpring
        target: sheet.isOpen ? 1.0 : 0.0
        stiffness: sheet.isOpen ? 310 : 380
        dampingRatio: sheet.isOpen ? 0.90 : 1.00
    }

    width: Math.min(368, sceneWidth - 36)
    height: Math.min(sceneHeight - 120, labCol.implicitHeight + 36)
    x: sceneWidth - width - 20 + (1.0 - openSpring.value) * 44
    y: Math.round((sceneHeight - height - 56) * 0.5)
    opacity: Math.max(0.0, Math.min(1.0, openSpring.value * 1.35))
    visible: openSpring.value > 0.01

    LiquidGlass {
        anchors.fill: parent
        blurSource: sheet.blurSource
        sharpSource: sheet.sharpSource
        sceneWidth: sheet.sceneWidth
        sceneHeight: sheet.sceneHeight
        originX: sheet.x
        originY: sheet.y
        glassRadius: 24
        shadowPad: 48
        tintColor: Qt.rgba(0.063, 0.078, 0.110, 0.68)
        borderColor: Qt.rgba(1.0, 0.97, 0.91, 0.22)
        refractStrength: 4.2
        shadowStrength: 0.90
        reducedTransparency: sheet.reducedTransparency
    }

    HoverHandler { onHoveredChanged: sheet.hovered = hovered }
    MouseArea { anchors.fill: parent; onClicked: function(m) { m.accepted = true } }

    ColumnLayout {
        id: labCol
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 18
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            Column {
                Layout.fillWidth: true
                spacing: 2
                Text { text: "World Lab"; color: "#FFFBF2"; font.pixelSize: 18; font.weight: Font.DemiBold; renderType: Text.NativeRendering }
                Text { text: "GPU pass profiler & creative capture"; color: Qt.rgba(0.84, 0.85, 0.88, 0.70); font.pixelSize: 12; renderType: Text.NativeRendering }
            }
            GlassButton { text: "Close"; compact: true; subtle: true; onClicked: studio.closeSheets() }
        }

        /* Monospace Live Telemetry Box */
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: telCol.implicitHeight + 20
            radius: 14
            color: Qt.rgba(0.04, 0.05, 0.08, 0.62)
            border.width: 1
            border.color: Qt.rgba(1.0, 0.97, 0.91, 0.12)

            Column {
                id: telCol
                anchors.fill: parent
                anchors.margins: 10
                spacing: 4

                readonly property var st: studio.engineStatus || ({})
                readonly property string thermalSummary: {
                    var parts = []
                    var t = Number(st.gpu_temp_c || 0)
                    var w = Number(st.gpu_power_w || 0)
                    var rpm = Number(st.fan_rpm || 0)
                    if (t > 0) parts.push(Math.round(t) + "°C")
                    if (w > 0) parts.push(Math.round(w) + " W")
                    if (rpm > 0) parts.push(Math.round(rpm) + " RPM")
                    return parts.join(" · ")
                }
                Text {
                    text: "GL:    " + String(telCol.st.gl_version || "initializing…")
                    color: "#FFFBF2"; font.family: "JetBrains Mono, monospace"; font.pixelSize: 11
                    elide: Text.ElideRight; width: parent.width; renderType: Text.NativeRendering
                }
                Text {
                    text: "Tier:  " + studio.gpuTier + " · scale " + Math.round(studio.dynamicScale * 100) + "%" + (studio.hasCompute ? " · compute" : " · frag-only")
                    color: "#D5D7DF"; font.family: "JetBrains Mono, monospace"; font.pixelSize: 11
                    elide: Text.ElideRight; width: parent.width; renderType: Text.NativeRendering
                }
                Text {
                    text: "UI:    " + springClock.presentFps.toFixed(1) + " Hz (p50 " + springClock.p50Ms.toFixed(2) + " / p95 " + springClock.p95Ms.toFixed(2) + " ms)"
                    color: "#F6CE91"; font.family: "JetBrains Mono, monospace"; font.pixelSize: 11
                    elide: Text.ElideRight; width: parent.width; renderType: Text.NativeRendering
                }
                Text {
                    text: "GPU:   " + Number(telCol.st.gpu_ms || 0).toFixed(2) + " ms · Sim " + Number(telCol.st.sim_ms || 0).toFixed(2) + " · Main " + Number(telCol.st.main_ms || 0).toFixed(2)
                    color: "#D5D7DF"; font.family: "JetBrains Mono, monospace"; font.pixelSize: 11
                    elide: Text.ElideRight; width: parent.width; renderType: Text.NativeRendering
                }
                Text {
                    text: "Post:  Bloom " + Number(telCol.st.bloom_ms || 0).toFixed(2) + " ms · Comp " + Number(telCol.st.comp_ms || 0).toFixed(2) + " ms"
                    color: "#D5D7DF"; font.family: "JetBrains Mono, monospace"; font.pixelSize: 11
                    elide: Text.ElideRight; width: parent.width; renderType: Text.NativeRendering
                }
                Text {
                    visible: telCol.thermalSummary.length > 0
                    text: "Therm: " + telCol.thermalSummary
                    color: "#D5D7DF"; font.family: "JetBrains Mono, monospace"; font.pixelSize: 11
                    elide: Text.ElideRight; width: parent.width; renderType: Text.NativeRendering
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Text { text: "A/B split-screen compare"; color: "#FFFBF2"; font.pixelSize: 13; Layout.fillWidth: true; renderType: Text.NativeRendering }
            GlassSwitch {
                checked: sheet.splitEnabled
                onToggled: function(v) {
                    sheet.splitEnabled = v
                    studio.setLabSplit(v, sheet.splitX)
                }
            }
        }

        GlassSlider {
            Layout.fillWidth: true
            visible: sheet.splitEnabled
            from: 0.1
            to: 0.9
            stepSize: 0.01
            value: sheet.splitX
            onMoved: function(v) {
                sheet.splitX = v
                studio.setLabSplit(sheet.splitEnabled, v)
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 8
            rowSpacing: 8

            GlassButton { Layout.fillWidth: true; text: "Fresh seed"; compact: true; subtle: true; onClicked: studio.freshSeed() }
            GlassButton { Layout.fillWidth: true; text: "Reload shaders"; compact: true; subtle: true; onClicked: studio.reloadShaders() }
            GlassButton { Layout.fillWidth: true; text: "Export 4K PNG"; compact: true; subtle: true; onClicked: studio.exportCapture("png") }
            GlassButton { Layout.fillWidth: true; text: "Export 15s MP4"; compact: true; subtle: true; onClicked: studio.exportCapture("mp4") }
        }

        Text {
            Layout.fillWidth: true
            visible: studio.labNotice.length > 0
            text: studio.labNotice
            color: "#F6CE91"
            font.pixelSize: 12
            wrapMode: Text.WordWrap
            renderType: Text.NativeRendering
        }
    }
}
