import QtQuick
import QtQuick.Layouts
import LullStudio 1.0
import "../components"

/* Bespoke Warm Optical Liquid Glass Look & Clocks Sheet:
   - Anchors dynamically OPPOSITE the active clock so you watch every change live
   - Diegetic-aware Timepiece section: honors built-in world clocks cleanly and
     curates a razor-sharp 6-face fallback grid for abstract & atmospheric worlds
   - Interactive 5-point Spatial Placement Pad + Atmosphere + Per-World Scene Tuning */
Item {
    id: sheet

    required property var blurSource
    required property var sharpSource
    required property real sceneWidth
    required property real sceneHeight
    property bool isOpen: false
    property bool reducedTransparency: false
    property bool hovered: false

    property bool fineExpanded: false

    readonly property string curClockMode: studio.clockMode
    readonly property bool anchorLeft: curClockMode === "classic"
        ? (studio.effectiveClockZone === "top_right" || studio.effectiveClockZone === "bottom_right")
        : (studio.activeWorldId === "rainroom"
           || studio.activeWorldId === "sumi"
           || studio.activeWorldId === "aerostat"
           || studio.activeWorldId === "carillon"
           || studio.activeWorldId === "aurora")
    readonly property string curClockStyle: String(studio.settings.clock_style || "auto")
    readonly property string curClockPos: String(studio.settings.clock_pos || "auto")
    readonly property string curAmber: String(studio.settings.amber_mode || "auto")
    readonly property string curMedia: String(studio.settings.media_mode || "playing")
    readonly property real curBloom: Number(studio.settings.bloom !== undefined ? studio.settings.bloom : 1.0)

    SpringValue {
        id: openSpring
        target: sheet.isOpen ? 1.0 : 0.0
        stiffness: sheet.isOpen ? 310 : 380
        dampingRatio: sheet.isOpen ? 0.90 : 1.00
    }

    SpringValue {
        id: fineSpring
        target: sheet.fineExpanded ? 1.0 : 0.0
        stiffness: 420
        dampingRatio: 0.92
    }

    width: Math.min(392, sceneWidth - 36)
    height: Math.min(sceneHeight - 114, 628)
    x: sheet.anchorLeft
        ? (20 - (1.0 - openSpring.value) * 44)
        : (sceneWidth - width - 20 + (1.0 - openSpring.value) * 44)
    y: Math.round((sceneHeight - height - 54) * 0.5)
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
        glassRadius: 26
        shadowPad: 48
        tintColor: Qt.rgba(0.063, 0.078, 0.110, 0.64)
        borderColor: Qt.rgba(1.0, 0.97, 0.91, 0.22)
        refractStrength: 4.6
        shadowStrength: 0.90
        reducedTransparency: sheet.reducedTransparency
    }

    HoverHandler {
        onHoveredChanged: sheet.hovered = hovered
    }

    MouseArea {
        anchors.fill: parent
        onClicked: function(mouse) { mouse.accepted = true }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18
        spacing: 12

        /* Header */
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Column {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    text: "Look & Clocks"
                    color: "#FFFBF2"
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                    renderType: Text.NativeRendering
                }
                Text {
                    text: "Every adjustment previews live on the canvas"
                    color: Qt.rgba(0.84, 0.85, 0.88, 0.72)
                    font.pixelSize: 12
                    renderType: Text.NativeRendering
                }
            }
            GlassButton {
                text: "Close"
                compact: true
                subtle: true
                onClicked: studio.closeSheets()
            }
        }

        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: width
            contentHeight: bodyCol.implicitHeight + 8
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Column {
                id: bodyCol
                width: parent.width
                spacing: 16

                /* ========= SECTION 1: TIMEPIECE ========= */
                Column {
                    width: parent.width
                    spacing: 10

                    Text {
                        text: "TIMEPIECE"
                        color: Qt.rgba(0.965, 0.808, 0.569, 0.82)
                        font.pixelSize: 11
                        font.weight: Font.Bold
                        font.letterSpacing: 1.1
                        renderType: Text.NativeRendering
                    }

                    /* Clean 3-Mode Selector: Built-in (default) · Classic Overlay · Off */
                    GlassSegmentControl {
                        width: parent.width
                        options: [
                            { id: "builtin", label: "Built-in" },
                            { id: "classic", label: "Classic" },
                            { id: "off",     label: "Off" }
                        ]
                        currentValue: sheet.curClockMode
                        onSelected: function(v) { studio.setClockMode(String(v)) }
                    }

                    /* Built-in World-Native Clock Card */
                    Rectangle {
                        width: parent.width
                        height: builtInRow.implicitHeight + 22
                        radius: 14
                        visible: sheet.curClockMode === "builtin"
                        color: Qt.rgba(0.965, 0.808, 0.569, 0.09)
                        border.width: 1
                        border.color: Qt.rgba(0.965, 0.808, 0.569, 0.28)

                        RowLayout {
                            id: builtInRow
                            anchors.fill: parent
                            anchors.margins: 11
                            spacing: 10

                            Rectangle {
                                implicitWidth: 32
                                implicitHeight: 32
                                radius: 10
                                color: Qt.rgba(0.965, 0.808, 0.569, 0.16)
                                border.width: 1
                                border.color: Qt.rgba(0.965, 0.808, 0.569, 0.34)
                                DockIcon {
                                    anchors.centerIn: parent
                                    iconName: "clock"
                                    iconSize: 16
                                    iconColor: "#F6CE91"
                                }
                            }

                            Column {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    text: studio.activeWorldClockLabel || "Built-in timepiece"
                                    color: "#FFFBF2"
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                    width: parent.width
                                    renderType: Text.NativeRendering
                                }
                                Text {
                                    text: "Crafted natively for " + studio.activeWorldName
                                    color: Qt.rgba(0.84, 0.85, 0.88, 0.72)
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                    width: parent.width
                                    renderType: Text.NativeRendering
                                }
                            }
                        }
                    }

                    /* Off State Quiet Note */
                    Text {
                        width: parent.width
                        visible: sheet.curClockMode === "off"
                        text: "Clocks hidden — pure screensaver canvas."
                        color: Qt.rgba(0.84, 0.85, 0.88, 0.68)
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        renderType: Text.NativeRendering
                    }

                    /* Classic GPU-Baked Card (for the 18 worlds with native baked Classic clocks) */
                    Rectangle {
                        width: parent.width
                        height: classicBakedRow.implicitHeight + 22
                        radius: 14
                        visible: sheet.curClockMode === "classic" && !studio.activeWorldIsDiegetic
                        color: Qt.rgba(1.0, 0.98, 0.94, 0.05)
                        border.width: 1
                        border.color: Qt.rgba(1.0, 0.97, 0.91, 0.16)

                        RowLayout {
                            id: classicBakedRow
                            anchors.fill: parent
                            anchors.margins: 11
                            spacing: 10

                            Rectangle {
                                implicitWidth: 32
                                implicitHeight: 32
                                radius: 10
                                color: Qt.rgba(1.0, 0.98, 0.94, 0.08)
                                border.width: 1
                                border.color: Qt.rgba(1.0, 0.97, 0.91, 0.18)
                                DockIcon {
                                    anchors.centerIn: parent
                                    iconName: "clock"
                                    iconSize: 16
                                    iconColor: "#FFFBF2"
                                }
                            }

                            Column {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    text: "Classic themed timepiece"
                                    color: "#FFFBF2"
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                    width: parent.width
                                    renderType: Text.NativeRendering
                                }
                                Text {
                                    text: "Clean corner readout styled for " + studio.activeWorldName
                                    color: Qt.rgba(0.84, 0.85, 0.88, 0.72)
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                    width: parent.width
                                    renderType: Text.NativeRendering
                                }
                            }
                        }
                    }

                    /* Curated 6-Face Classic Overlay Grid (for the 6 architectural worlds in Classic mode) */
                    Column {
                        width: parent.width
                        spacing: 10
                        visible: sheet.curClockMode === "classic" && studio.activeWorldIsDiegetic

                        Grid {
                            width: parent.width
                            columns: 2
                            columnSpacing: 8
                            rowSpacing: 8

                            Repeater {
                                model: studio.clockStyles
                                delegate: Item {
                                    id: tile
                                    required property var modelData
                                    width: Math.floor((bodyCol.width - 8) / 2)
                                    height: 54
                                    readonly property bool isCur: sheet.curClockStyle === modelData.id

                                    SpringValue {
                                        id: tileScale
                                        target: tileMa.pressed ? 0.965 : (tileMa.containsMouse ? 1.015 : 1.0)
                                        stiffness: 680
                                        dampingRatio: 0.78
                                    }

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: 13
                                        scale: tileScale.value
                                        color: tile.isCur
                                            ? Qt.rgba(0.965, 0.808, 0.569, 0.18)
                                            : Qt.rgba(1.0, 0.98, 0.94, tileMa.containsMouse ? 0.09 : 0.04)
                                        border.width: 1
                                        border.color: tile.isCur
                                            ? Qt.rgba(0.965, 0.808, 0.569, 0.54)
                                            : Qt.rgba(1.0, 0.97, 0.91, tileMa.containsMouse ? 0.18 : 0.09)

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 10
                                            anchors.rightMargin: 10
                                            spacing: 8

                                            Rectangle {
                                                implicitWidth: 38
                                                implicitHeight: 32
                                                radius: 8
                                                color: tile.isCur
                                                    ? Qt.rgba(0.965, 0.808, 0.569, 0.16)
                                                    : Qt.rgba(0.04, 0.05, 0.08, 0.55)
                                                border.width: 1
                                                border.color: tile.isCur
                                                    ? Qt.rgba(0.965, 0.808, 0.569, 0.36)
                                                    : Qt.rgba(1.0, 0.97, 0.91, 0.10)

                                                Text {
                                                    anchors.centerIn: parent
                                                    text: tile.modelData.glyph || "09"
                                                    color: tile.isCur ? "#F6CE91" : "#FFFBF2"
                                                    font.pixelSize: tile.modelData.glyph && tile.modelData.glyph.length > 2 ? 11 : 15
                                                    font.weight: Font.DemiBold
                                                    renderType: Text.NativeRendering
                                                }
                                            }

                                            Column {
                                                Layout.fillWidth: true
                                                spacing: 1
                                                Text {
                                                    text: tile.modelData.label
                                                    color: tile.isCur ? "#F6CE91" : "#FFFBF2"
                                                    font.pixelSize: 13
                                                    font.weight: tile.isCur ? Font.DemiBold : Font.Medium
                                                    elide: Text.ElideRight
                                                    width: parent.width
                                                    renderType: Text.NativeRendering
                                                }
                                                Text {
                                                    text: tile.modelData.desc || ""
                                                    color: Qt.rgba(0.84, 0.85, 0.88, 0.65)
                                                    font.pixelSize: 10
                                                    elide: Text.ElideRight
                                                    width: parent.width
                                                    renderType: Text.NativeRendering
                                                }
                                            }
                                        }
                                    }

                                    MouseArea {
                                        id: tileMa
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: studio.updateSettings({ clock_style: tile.modelData.id, clock_mode: "classic", show_clock: true })
                                    }
                                }
                            }
                        }

                        /* Interactive 5-Point Spatial Placement Pad */
                        Column {
                            width: parent.width
                            spacing: 6

                            RowLayout {
                                width: parent.width
                                Text {
                                    text: "Placement"
                                    color: "#D5D7DF"
                                    font.pixelSize: 12
                                    Layout.fillWidth: true
                                    renderType: Text.NativeRendering
                                }
                                GlassButton {
                                    text: "Auto (Per World)"
                                    compact: true
                                    buttonHeight: 26
                                    fontSize: 11
                                    horizontalPadding: 10
                                    subtle: sheet.curClockPos !== "auto"
                                    active: sheet.curClockPos === "auto"
                                    onClicked: studio.setSetting("clock_pos", "auto")
                                }
                            }

                            Rectangle {
                                id: padCanvas
                                width: parent.width
                                height: 86
                                radius: 14
                                color: Qt.rgba(0.04, 0.05, 0.08, 0.58)
                                border.width: 1
                                border.color: Qt.rgba(1.0, 0.97, 0.91, 0.14)

                                /* Subtle horizon guide line */
                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.margins: 12
                                    y: parent.height * 0.5
                                    height: 1
                                    color: Qt.rgba(1.0, 0.97, 0.91, 0.06)
                                }

                                Repeater {
                                    model: [
                                        { id: "top_left",    label: "Top Left",    ax: 0.0, ay: 0.0 },
                                        { id: "top_right",   label: "Top Right",   ax: 1.0, ay: 0.0 },
                                        { id: "center",      label: "Center",      ax: 0.5, ay: 0.5 },
                                        { id: "bottom_left", label: "Bottom Left", ax: 0.0, ay: 1.0 }
                                    ]
                                    delegate: GlassButton {
                                        required property var modelData
                                        text: modelData.label
                                        compact: true
                                        buttonHeight: 26
                                        fontSize: 11
                                        horizontalPadding: 10
                                        subtle: sheet.curClockPos !== modelData.id
                                        active: sheet.curClockPos === modelData.id
                                        x: 8 + (padCanvas.width - width - 16) * modelData.ax
                                        y: 8 + (padCanvas.height - height - 16) * modelData.ay
                                        onClicked: studio.setSetting("clock_pos", modelData.id)
                                    }
                                }
                            }
                        }
                    }

                    /* Shared Format & Soft Presence Controls (for both Built-in and Classic modes) */
                    Column {
                        width: parent.width
                        spacing: 10
                        visible: sheet.curClockMode !== "off"

                        RowLayout {
                            width: parent.width
                            Text {
                                text: "24-hour time"
                                color: "#FFFBF2"
                                font.pixelSize: 13
                                Layout.fillWidth: true
                                renderType: Text.NativeRendering
                            }
                            GlassSwitch {
                                checked: Boolean(studio.settings.clock_24h !== undefined ? studio.settings.clock_24h : false)
                                onToggled: function(v) { studio.setSetting("clock_24h", v) }
                            }
                        }

                        RowLayout {
                            width: parent.width
                            Text {
                                text: "Soft night presence"
                                color: "#FFFBF2"
                                font.pixelSize: 13
                                Layout.fillWidth: true
                                renderType: Text.NativeRendering
                            }
                            GlassSwitch {
                                checked: Boolean(studio.settings.clock_subtle)
                                onToggled: function(v) { studio.setSetting("clock_subtle", v) }
                            }
                        }
                    }
                }

                Rectangle { width: parent.width; height: 1; color: Qt.rgba(1.0, 0.97, 0.91, 0.12) }

                /* ========= SECTION 2: ATMOSPHERE ========= */
                Column {
                    width: parent.width
                    spacing: 10

                    Text {
                        text: "ATMOSPHERE"
                        color: Qt.rgba(0.965, 0.808, 0.569, 0.82)
                        font.pixelSize: 11
                        font.weight: Font.Bold
                        font.letterSpacing: 1.1
                        renderType: Text.NativeRendering
                    }

                    Column {
                        width: parent.width
                        spacing: 5
                        Text { text: "Amber warmth"; color: "#D5D7DF"; font.pixelSize: 12; renderType: Text.NativeRendering }
                        GlassSegmentControl {
                            width: parent.width
                            options: [
                                { id: "off", label: "Off" },
                                { id: "auto", label: "Night" },
                                { id: "on", label: "On" }
                            ]
                            currentValue: sheet.curAmber
                            onSelected: function(v) { studio.setSetting("amber_mode", v) }
                        }
                    }

                    Column {
                        width: parent.width
                        spacing: 5
                        Text { text: "Now Playing"; color: "#D5D7DF"; font.pixelSize: 12; renderType: Text.NativeRendering }
                        GlassSegmentControl {
                            width: parent.width
                            options: [
                                { id: "off", label: "Off" },
                                { id: "playing", label: "When Playing" },
                                { id: "always", label: "Always" }
                            ]
                            currentValue: sheet.curMedia
                            onSelected: function(v) { studio.updateSettings({ media_mode: v, show_media: v !== "off" }) }
                        }
                    }

                    Column {
                        width: parent.width
                        spacing: 5
                        Text { text: "Focus timer"; color: "#D5D7DF"; font.pixelSize: 12; renderType: Text.NativeRendering }
                        GlassSegmentControl {
                            width: parent.width
                            options: [
                                { id: 0, label: "Off" },
                                { id: 25, label: "25 min" },
                                { id: 50, label: "50 min" }
                            ]
                            currentValue: studio.focusMinutes
                            onSelected: function(v) { studio.setFocusTimer(Number(v)) }
                        }
                    }
                }

                Rectangle { width: parent.width; height: 1; color: Qt.rgba(1.0, 0.97, 0.91, 0.12) }

                /* ========= SECTION 3: SCENE TUNING ========= */
                Column {
                    width: parent.width
                    spacing: 10

                    RowLayout {
                        width: parent.width
                        Text {
                            text: "SCENE TUNING"
                            color: Qt.rgba(0.965, 0.808, 0.569, 0.82)
                            font.pixelSize: 11
                            font.weight: Font.Bold
                            font.letterSpacing: 1.1
                            Layout.fillWidth: true
                            renderType: Text.NativeRendering
                        }
                        GlassButton {
                            text: "Reset"
                            compact: true
                            buttonHeight: 26
                            fontSize: 11
                            subtle: true
                            onClicked: studio.resetActiveScene()
                        }
                    }

                    /* Dynamic per-world custom parameters */
                    Repeater {
                        model: studio.activeWorldParams
                        delegate: Column {
                            required property var modelData
                            width: bodyCol.width
                            spacing: 2
                            RowLayout {
                                width: parent.width
                                Text {
                                    text: modelData.label || modelData.name
                                    color: "#D5D7DF"
                                    font.pixelSize: 12
                                    Layout.fillWidth: true
                                    renderType: Text.NativeRendering
                                }
                                Text {
                                    text: Number(modelData.value !== undefined ? modelData.value : modelData.default).toFixed(2)
                                    color: "#F6CE91"
                                    font.pixelSize: 12
                                    font.weight: Font.DemiBold
                                    renderType: Text.NativeRendering
                                }
                            }
                            GlassSlider {
                                width: parent.width
                                from: Number(modelData.min !== undefined ? modelData.min : 0.0)
                                to: Number(modelData.max !== undefined ? modelData.max : 1.0)
                                value: Number(modelData.value !== undefined ? modelData.value : modelData.default)
                                onMoved: function(v) { studio.setWorldParam(modelData.name, v) }
                            }
                        }
                    }

                    /* Motion pace */
                    Column {
                        width: parent.width
                        spacing: 2
                        RowLayout {
                            width: parent.width
                            Text { text: "Motion pace"; color: "#D5D7DF"; font.pixelSize: 12; Layout.fillWidth: true; renderType: Text.NativeRendering }
                            Text { text: studio.speed.toFixed(2) + "×"; color: "#F6CE91"; font.pixelSize: 12; font.weight: Font.DemiBold; renderType: Text.NativeRendering }
                        }
                        GlassSlider {
                            width: parent.width
                            from: 0.2
                            to: 2.0
                            stepSize: 0.05
                            value: studio.speed
                            onMoved: function(v) { studio.speed = v }
                        }
                    }

                    GlassButton {
                        text: "Fresh simulation seed"
                        compact: true
                        subtle: true
                        visible: studio.activeWorldHasPasses
                        onClicked: studio.freshSeed()
                    }

                    /* Collapsible Fine Adjustments */
                    Item {
                        width: parent.width
                        height: 30
                        RowLayout {
                            anchors.fill: parent
                            Text {
                                text: "Fine adjustments"
                                color: "#FFFBF2"
                                font.pixelSize: 13
                                font.weight: Font.Medium
                                Layout.fillWidth: true
                                renderType: Text.NativeRendering
                            }
                            Text {
                                text: "▾"
                                color: "#D5D7DF"
                                font.pixelSize: 14
                                rotation: fineSpring.value * 180
                                renderType: Text.NativeRendering
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: sheet.fineExpanded = !sheet.fineExpanded
                        }
                    }

                    Item {
                        width: parent.width
                        height: Math.max(0, fineSpring.value * fineBody.implicitHeight)
                        clip: true
                        visible: fineSpring.value > 0.01

                        Column {
                            id: fineBody
                            width: parent.width
                            spacing: 10

                            Column {
                                width: parent.width
                                spacing: 2
                                RowLayout {
                                    width: parent.width
                                    Text { text: "Glow & bloom"; color: "#D5D7DF"; font.pixelSize: 12; Layout.fillWidth: true; renderType: Text.NativeRendering }
                                    Text { text: Math.round(sheet.curBloom * 100) + "%"; color: "#F6CE91"; font.pixelSize: 12; font.weight: Font.DemiBold; renderType: Text.NativeRendering }
                                }
                                GlassSlider {
                                    width: parent.width
                                    from: 0.0
                                    to: 2.0
                                    stepSize: 0.05
                                    value: sheet.curBloom
                                    onMoved: function(v) { studio.setSetting("bloom", Math.round(v * 1000) / 1000) }
                                }
                            }

                            Repeater {
                                model: [
                                    { key: "touch_canvas",     label: "Canvas touch ripples",      def: true },
                                    { key: "vinyl_mood",       label: "Album art color glow",      def: true },
                                    { key: "room_light_auto",  label: "Room-light contrast",       def: true },
                                    { key: "weather_enabled",  label: "Local weather infusion",    def: false },
                                    { key: "terrarium_memory", label: "Remember simulation state", def: true },
                                    { key: "audio_reactive",   label: "System audio reactivity",   def: false }
                                ]
                                delegate: RowLayout {
                                    required property var modelData
                                    width: fineBody.width
                                    Text {
                                        text: modelData.label
                                        color: "#FFFBF2"
                                        font.pixelSize: 13
                                        Layout.fillWidth: true
                                        renderType: Text.NativeRendering
                                    }
                                    GlassSwitch {
                                        checked: Boolean(studio.settings[modelData.key] !== undefined ? studio.settings[modelData.key] : modelData.def)
                                        onToggled: function(v) {
                                            if (modelData.key === "weather_enabled") {
                                                studio.updateSettings({ weather_enabled: v, show_weather: v })
                                            } else {
                                                studio.setSetting(modelData.key, v)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
