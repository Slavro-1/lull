import QtQuick
import QtQuick.Layouts
import LullStudio 1.0
import "../components"

/* Bespoke In-Canvas Warm Optical Liquid Glass Settings Sheet (ZERO stock GNOME/Adwaita look!):
   Centered 700 px floating glass sheet with gliding 3-tab capsule (Playback · Desktop · Tools),
   live current-world hero banner, custom champagne switches/selectors, and inline reset confirmation. */
Item {
    id: sheet

    required property var blurSource
    required property var sharpSource
    required property real sceneWidth
    required property real sceneHeight
    property bool isOpen: false
    property bool reducedTransparency: false
    property bool hovered: false

    property string activeTab: "playback" /* playback | desktop | tools */
    property bool confirmingReset: false

    onIsOpenChanged: {
        if (!isOpen) confirmingReset = false
    }

    SpringValue {
        id: openSpring
        target: sheet.isOpen ? 1.0 : 0.0
        stiffness: sheet.isOpen ? 320 : 400
        dampingRatio: sheet.isOpen ? 0.90 : 1.00
    }

    readonly property bool idleEnabled: Boolean(studio.desktopState.idle_enabled)
    readonly property int idleMinutes: Number(studio.desktopState.idle_minutes || 13)
    readonly property int snoozeMinutes: Number(studio.desktopState.snooze_minutes || 0)
    readonly property string curSnoozeId: snoozeMinutes < 0 ? "forever"
        : (snoozeMinutes >= 90 ? "120" : (snoozeMinutes >= 45 ? "60" : (snoozeMinutes > 0 ? "30" : "off")))

    anchors.fill: parent
    visible: openSpring.value > 0.01

    /* Soft 16% obsidian canvas dim behind modal sheet (click outside to dismiss) */
    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(0.02, 0.025, 0.04, 0.24 * openSpring.value)
        MouseArea {
            anchors.fill: parent
            onClicked: studio.closeSheets()
        }
    }

    /* Centered Warm Optical Glass Card */
    Item {
        id: card
        width: Math.min(720, sheet.sceneWidth - 48)
        height: Math.min(sheet.sceneHeight * 0.84, 620)
        x: Math.round((sheet.sceneWidth - width) * 0.5)
        y: Math.round((sheet.sceneHeight - height) * 0.5) + (1.0 - openSpring.value) * 18
        scale: 0.965 + 0.035 * openSpring.value
        opacity: Math.max(0.0, Math.min(1.0, openSpring.value * 1.35))

        LiquidGlass {
            anchors.fill: parent
            blurSource: sheet.blurSource
            sharpSource: sheet.sharpSource
            sceneWidth: sheet.sceneWidth
            sceneHeight: sheet.sceneHeight
            originX: card.x
            originY: card.y
            glassRadius: 28
            shadowPad: 56
            tintColor: Qt.rgba(0.058, 0.072, 0.104, 0.72)
            borderColor: Qt.rgba(1.0, 0.97, 0.91, 0.22)
            refractStrength: 3.8
            shadowStrength: 0.95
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
            anchors.margins: 22
            spacing: 16

            /* Top Header + Gliding 3-Tab Pill Switcher */
            RowLayout {
                Layout.fillWidth: true
                spacing: 14

                Column {
                    spacing: 2
                    Text {
                        text: "Settings"
                        color: "#FFFBF2"
                        font.pixelSize: 20
                        font.weight: Font.DemiBold
                        renderType: Text.NativeRendering
                    }
                    Text {
                        text: "Lull Studio · v" + studio.appVersion
                        color: Qt.rgba(0.84, 0.85, 0.88, 0.68)
                        font.pixelSize: 12
                        renderType: Text.NativeRendering
                    }
                }

                Item { Layout.fillWidth: true }

                GlassSegmentControl {
                    implicitWidth: Math.min(310, card.width - 230)
                    controlHeight: 38
                    fontSize: 13
                    options: [
                        { id: "playback", label: "Playback" },
                        { id: "desktop",  label: "Desktop" },
                        { id: "tools",    label: studio.updateAvailable ? "Tools •" : "Tools" }
                    ]
                    currentValue: sheet.activeTab
                    onSelected: function(v) { sheet.activeTab = String(v) }
                }

                GlassButton {
                    text: "Done"
                    compact: true
                    subtle: true
                    onClicked: studio.closeSheets()
                }
            }

            /* Scrollable Tab Content */
            Flickable {
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: width
                contentHeight: tabBody.implicitHeight + 12
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                Column {
                    id: tabBody
                    width: parent.width
                    spacing: 14

                    /* =========================================================
                       TAB 1: PLAYBACK, PACING & INTERFACE COMFORT
                       ========================================================= */
                    Column {
                        width: parent.width
                        spacing: 14
                        visible: sheet.activeTab === "playback"

                        /* Live Current-World Hero Card */
                        Rectangle {
                            width: parent.width
                            height: 86
                            radius: 18
                            color: Qt.rgba(1.0, 0.98, 0.94, 0.05)
                            border.width: 1
                            border.color: Qt.rgba(1.0, 0.97, 0.91, 0.13)

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 14

                                Item {
                                    id: miniPreview
                                    implicitWidth: 110
                                    implicitHeight: 62
                                    layer.enabled: true
                                    layer.smooth: true
                                    layer.effect: ShaderEffect {
                                        property size u_Size: Qt.size(miniPreview.width, miniPreview.height)
                                        property real u_Radius: 11.0
                                        fragmentShader: shaderDirUrl + "/rounded_card.frag.qsb"
                                    }
                                    Rectangle { anchors.fill: parent; color: "#141821" }
                                    Image {
                                        anchors.fill: parent
                                        source: studio.activeWorldThumbUrl
                                        fillMode: Image.PreserveAspectCrop
                                        smooth: true
                                    }
                                }

                                Column {
                                    Layout.fillWidth: true
                                    spacing: 3
                                    Text {
                                        text: studio.activeWorldName
                                        color: "#FFFBF2"
                                        font.pixelSize: 16
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideRight
                                        width: parent.width
                                        renderType: Text.NativeRendering
                                    }
                                    Text {
                                        text: studio.rotationRemainingText
                                        color: Qt.rgba(0.84, 0.85, 0.88, 0.74)
                                        font.pixelSize: 12
                                        elide: Text.ElideRight
                                        width: parent.width
                                        renderType: Text.NativeRendering
                                    }
                                }

                                GlassButton {
                                    text: "Next World"
                                    compact: true
                                    subtle: true
                                    onClicked: studio.rotatePlaylistWorld()
                                }

                                GlassButton {
                                    text: "Start Screensaver"
                                    compact: true
                                    accent: true
                                    onClicked: {
                                        studio.closeSheets()
                                        studio.startScreensaver()
                                    }
                                }
                            }
                        }

                        /* Card: World Rotation */
                        Rectangle {
                            width: parent.width
                            implicitHeight: rotCol.implicitHeight + 28
                            radius: 18
                            color: Qt.rgba(1.0, 0.98, 0.94, 0.04)
                            border.width: 1
                            border.color: Qt.rgba(1.0, 0.97, 0.91, 0.11)

                            Column {
                                id: rotCol
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 12

                                Text {
                                    text: "WORLD ROTATION"
                                    color: Qt.rgba(0.965, 0.808, 0.569, 0.82)
                                    font.pixelSize: 11
                                    font.weight: Font.Bold
                                    font.letterSpacing: 1.1
                                    renderType: Text.NativeRendering
                                }

                                RowLayout {
                                    width: parent.width
                                    spacing: 12
                                    Column {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text { text: "Mood playlist"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.Medium; renderType: Text.NativeRendering }
                                        Text { text: "Cycles smoothly while Studio or Wallpaper runs"; color: Qt.rgba(0.84, 0.85, 0.88, 0.68); font.pixelSize: 12; renderType: Text.NativeRendering }
                                    }
                                    GlassSelect {
                                        implicitWidth: 215
                                        options: studio.playlistChoices
                                        currentValue: String(studio.settings.playlist || "all")
                                        onSelected: function(v) { studio.updateSettings({ playlist: v, day_arc: v === "day_arc" }) }
                                    }
                                }

                                Rectangle { width: parent.width; height: 1; color: Qt.rgba(1.0, 0.97, 0.91, 0.08) }

                                RowLayout {
                                    width: parent.width
                                    spacing: 12
                                    Column {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text { text: "Auto-rotate interval"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.Medium; renderType: Text.NativeRendering }
                                        Text { text: "How often Lull crossfades to the next world"; color: Qt.rgba(0.84, 0.85, 0.88, 0.68); font.pixelSize: 12; renderType: Text.NativeRendering }
                                    }
                                    GlassSelect {
                                        implicitWidth: 215
                                        options: [
                                            { id: 0,  label: "Off" },
                                            { id: 5,  label: "Every 5 minutes" },
                                            { id: 10, label: "Every 10 minutes" },
                                            { id: 20, label: "Every 20 minutes" },
                                            { id: 30, label: "Every 30 minutes" }
                                        ]
                                        currentValue: Number(studio.settings.minutes !== undefined ? studio.settings.minutes : 10)
                                        onSelected: function(v) { studio.setSetting("minutes", Number(v)) }
                                    }
                                }

                                Rectangle { width: parent.width; height: 1; color: Qt.rgba(1.0, 0.97, 0.91, 0.08) }

                                RowLayout {
                                    width: parent.width
                                    spacing: 12
                                    Text { text: "Playback order"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.Medium; Layout.fillWidth: true; renderType: Text.NativeRendering }
                                    GlassSegmentControl {
                                        implicitWidth: 290
                                        options: [
                                            { id: "random",     label: "Random" },
                                            { id: "sequential", label: "Sequential" },
                                            { id: "day_arc",    label: "Day Arc" }
                                        ]
                                        currentValue: String(studio.settings.order || "random")
                                        onSelected: function(v) { studio.setSetting("order", v) }
                                    }
                                }
                            }
                        }

                        /* Card: Pacing & Comfort */
                        Rectangle {
                            width: parent.width
                            implicitHeight: perfCol.implicitHeight + 28
                            radius: 18
                            color: Qt.rgba(1.0, 0.98, 0.94, 0.04)
                            border.width: 1
                            border.color: Qt.rgba(1.0, 0.97, 0.91, 0.11)

                            Column {
                                id: perfCol
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 12

                                Text {
                                    text: "PACING & INTERFACE COMFORT"
                                    color: Qt.rgba(0.965, 0.808, 0.569, 0.82)
                                    font.pixelSize: 11
                                    font.weight: Font.Bold
                                    font.letterSpacing: 1.1
                                    renderType: Text.NativeRendering
                                }

                                RowLayout {
                                    width: parent.width
                                    spacing: 12
                                    Column {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text { text: "World frame pacing"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.Medium; renderType: Text.NativeRendering }
                                        Text {
                                            text: studio.gpuTier === "software"
                                                ? "Software renderer active · Power-saving scale & lighter glass enabled"
                                                : (studio.gpuTier === "integrated"
                                                    ? "Integrated GPU · Adaptive scale keeps motion smooth at " + studio.displayRefreshHz + " Hz"
                                                    : "UI glass & springs stay at native " + studio.displayRefreshHz + " Hz regardless of world pacing")
                                            color: Qt.rgba(0.84, 0.85, 0.88, 0.68)
                                            font.pixelSize: 12
                                            wrapMode: Text.WordWrap
                                            width: parent.width
                                            renderType: Text.NativeRendering
                                        }
                                    }
                                    GlassSegmentControl {
                                        implicitWidth: 256
                                        options: [
                                            { id: "silent",  label: "Eco" },
                                            { id: "whisper", label: "Smooth" },
                                            { id: "ultra",   label: "Native" }
                                        ]
                                        currentValue: String(studio.settings.pacing || "whisper")
                                        onSelected: function(v) { studio.setSetting("pacing", v) }
                                    }
                                }

                                Rectangle { width: parent.width; height: 1; color: Qt.rgba(1.0, 0.97, 0.91, 0.08) }

                                RowLayout {
                                    width: parent.width
                                    spacing: 12
                                    Column {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text { text: "Scene sharpness"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.Medium; renderType: Text.NativeRendering }
                                        Text {
                                            text: {
                                                var sw = Number(studio.engineStatus.scene_w || 0)
                                                var sh = Number(studio.engineStatus.scene_h || 0)
                                                var res = (sw > 0 && sh > 0) ? (" · Rendering " + sw + "×" + sh) : ""
                                                return "Auto guarantees ≥1080p SSAA clarity on discrete GPUs" + res
                                            }
                                            color: Qt.rgba(0.84, 0.85, 0.88, 0.68)
                                            font.pixelSize: 12
                                            wrapMode: Text.WordWrap
                                            width: parent.width
                                            renderType: Text.NativeRendering
                                        }
                                    }
                                    GlassSegmentControl {
                                        implicitWidth: 276
                                        options: [
                                            { id: "auto",   label: "Auto" },
                                            { id: "native", label: "1×" },
                                            { id: "crisp",  label: "1.25×" },
                                            { id: "ultra",  label: "1.5×" }
                                        ]
                                        currentValue: String(studio.settings.render_quality || "auto")
                                        onSelected: function(v) { studio.setSetting("render_quality", v) }
                                    }
                                }

                                Repeater {
                                    model: [
                                        { key: "battery_auto_eco",     title: "Battery auto-eco",           sub: "Step down world pacing automatically when unplugged", def: true },
                                        { key: "ui_clicks",            title: "Subtle tactile UI clicks",   sub: "Soft damped acoustic feedback when toggling controls", def: false },
                                        { key: "always_show_dock",     title: "Always show floating dock",  sub: "Keep the bottom Liquid Glass dock visible without auto-hiding", def: false },
                                        { key: "hide_resting_handle",  title: "Hide resting bottom handle", sub: "Leave a pure zero-chrome canvas when the dock sleeps", def: false },
                                        { key: "reduced_transparency", title: "Reduced transparency",       sub: "Use higher-contrast obsidian panels instead of live refraction", def: false },
                                        { key: "reduced_motion",       title: "Reduced motion",             sub: "Replace spring choreography with crisp immediate transitions", def: false }
                                    ]
                                    delegate: Column {
                                        required property var modelData
                                        width: perfCol.width
                                        spacing: 12

                                        Rectangle { width: parent.width; height: 1; color: Qt.rgba(1.0, 0.97, 0.91, 0.08) }

                                        RowLayout {
                                            width: parent.width
                                            spacing: 12
                                            Column {
                                                Layout.fillWidth: true
                                                spacing: 2
                                                Text { text: modelData.title; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.Medium; renderType: Text.NativeRendering }
                                                Text { text: modelData.sub; color: Qt.rgba(0.84, 0.85, 0.88, 0.68); font.pixelSize: 12; renderType: Text.NativeRendering }
                                            }
                                            GlassSwitch {
                                                checked: Boolean(studio.settings[modelData.key] !== undefined ? studio.settings[modelData.key] : modelData.def)
                                                onToggled: function(v) { studio.setSetting(modelData.key, v) }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    /* =========================================================
                       TAB 2: DESKTOP, AUTO-IDLE & BACKGROUND SURFACES
                       ========================================================= */
                    Column {
                        width: parent.width
                        spacing: 14
                        visible: sheet.activeTab === "desktop"

                        Rectangle {
                            width: parent.width
                            implicitHeight: idleCol.implicitHeight + 28
                            radius: 18
                            color: Qt.rgba(1.0, 0.98, 0.94, 0.04)
                            border.width: 1
                            border.color: Qt.rgba(1.0, 0.97, 0.91, 0.11)

                            Column {
                                id: idleCol
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 12

                                Text {
                                    text: "AUTO-IDLE SCREENSAVER"
                                    color: Qt.rgba(0.965, 0.808, 0.569, 0.82)
                                    font.pixelSize: 11
                                    font.weight: Font.Bold
                                    font.letterSpacing: 1.1
                                    renderType: Text.NativeRendering
                                }

                                RowLayout {
                                    width: parent.width
                                    spacing: 12
                                    Column {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text { text: "Enable auto-idle screensaver"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.Medium; renderType: Text.NativeRendering }
                                        Text { text: "Launches fullscreen Lull when away; videos, games & inhibitors are always honored"; color: Qt.rgba(0.84, 0.85, 0.88, 0.68); font.pixelSize: 12; renderType: Text.NativeRendering }
                                    }
                                    GlassSwitch {
                                        checked: sheet.idleEnabled
                                        onToggled: function(v) { studio.setIdleConfig(v, sheet.idleMinutes) }
                                    }
                                }

                                Column {
                                    width: parent.width
                                    spacing: 12
                                    visible: sheet.idleEnabled

                                    Rectangle { width: parent.width; height: 1; color: Qt.rgba(1.0, 0.97, 0.91, 0.08) }

                                    RowLayout {
                                        width: parent.width
                                        spacing: 12
                                        Text { text: "Idle delay"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.Medium; Layout.fillWidth: true; renderType: Text.NativeRendering }
                                        GlassSelect {
                                            implicitWidth: 215
                                            options: [
                                                { id: 5,  label: "5 minutes" },
                                                { id: 10, label: "10 minutes" },
                                                { id: 13, label: "13 minutes" },
                                                { id: 15, label: "15 minutes" },
                                                { id: 30, label: "30 minutes" }
                                            ]
                                            currentValue: sheet.idleMinutes
                                            onSelected: function(v) { studio.setIdleConfig(true, Number(v)) }
                                        }
                                    }

                                    Rectangle { width: parent.width; height: 1; color: Qt.rgba(1.0, 0.97, 0.91, 0.08) }

                                    RowLayout {
                                        width: parent.width
                                        spacing: 12
                                        Column {
                                            Layout.fillWidth: true
                                            spacing: 2
                                            Text { text: "Temporary snooze (Caffeine)"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.Medium; renderType: Text.NativeRendering }
                                            Text { text: "Pause automatic screensaver launch temporarily"; color: Qt.rgba(0.84, 0.85, 0.88, 0.68); font.pixelSize: 12; renderType: Text.NativeRendering }
                                        }
                                        GlassSelect {
                                            implicitWidth: 215
                                            options: [
                                                { id: "off",     label: "Active (not snoozed)" },
                                                { id: "30",      label: "Snooze 30 minutes" },
                                                { id: "60",      label: "Snooze 1 hour" },
                                                { id: "120",     label: "Snooze 2 hours" },
                                                { id: "forever", label: "Snooze until resumed" }
                                            ]
                                            currentValue: sheet.curSnoozeId
                                            onSelected: function(v) { studio.applySnooze(String(v)) }
                                        }
                                    }
                                }
                            }
                        }

                        Rectangle {
                            width: parent.width
                            implicitHeight: bgCol.implicitHeight + 28
                            radius: 18
                            color: Qt.rgba(1.0, 0.98, 0.94, 0.04)
                            border.width: 1
                            border.color: Qt.rgba(1.0, 0.97, 0.91, 0.11)

                            Column {
                                id: bgCol
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 12

                                Text {
                                    text: "BACKGROUND SURFACES"
                                    color: Qt.rgba(0.965, 0.808, 0.569, 0.82)
                                    font.pixelSize: 11
                                    font.weight: Font.Bold
                                    font.letterSpacing: 1.1
                                    renderType: Text.NativeRendering
                                }

                                RowLayout {
                                    width: parent.width
                                    spacing: 12
                                    Column {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text { text: "Live desktop wallpaper"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.Medium; renderType: Text.NativeRendering }
                                        Text { text: String(studio.desktopState.wallpaper_status || "Probing display session…"); color: Qt.rgba(0.84, 0.85, 0.88, 0.68); font.pixelSize: 12; renderType: Text.NativeRendering }
                                    }
                                    GlassSwitch {
                                        checked: Boolean(studio.desktopState.wallpaper_active)
                                        onToggled: function(v) { studio.toggleWallpaper(v) }
                                    }
                                }

                                Rectangle { width: parent.width; height: 1; color: Qt.rgba(1.0, 0.97, 0.91, 0.08) }

                                RowLayout {
                                    width: parent.width
                                    spacing: 12
                                    Column {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text { text: "Background ambient audio"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.Medium; renderType: Text.NativeRendering }
                                        Text { text: "Keep zero-GPU soundscape playing after closing Studio"; color: Qt.rgba(0.84, 0.85, 0.88, 0.68); font.pixelSize: 12; renderType: Text.NativeRendering }
                                    }
                                    GlassSwitch {
                                        checked: Boolean(studio.desktopState.ambient_active)
                                        onToggled: function(v) { studio.toggleAmbient(v) }
                                    }
                                }

                                Rectangle { width: parent.width; height: 1; color: Qt.rgba(1.0, 0.97, 0.91, 0.08) }

                                RowLayout {
                                    width: parent.width
                                    spacing: 12
                                    Column {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text { text: "Multi-monitor screensaver"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.Medium; renderType: Text.NativeRendering }
                                        Text { text: "How fullscreen Lull spans multiple displays"; color: Qt.rgba(0.84, 0.85, 0.88, 0.68); font.pixelSize: 12; renderType: Text.NativeRendering }
                                    }
                                    GlassSelect {
                                        implicitWidth: 230
                                        options: [
                                            { id: "mirror",       label: "Mirror across displays" },
                                            { id: "pair",         label: "Companion world pair" },
                                            { id: "independent",  label: "Independent per display" },
                                            { id: "primary_only", label: "Primary display only" }
                                        ]
                                        currentValue: String(studio.settings.multi_monitor || "mirror")
                                        onSelected: function(v) { studio.setSetting("multi_monitor", v) }
                                    }
                                }

                                Rectangle { width: parent.width; height: 1; color: Qt.rgba(1.0, 0.97, 0.91, 0.08) }

                                RowLayout {
                                    width: parent.width
                                    spacing: 12
                                    Column {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text { text: "Ambilight room/keyboard bridge"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.Medium; renderType: Text.NativeRendering }
                                        Text { text: "Stream 4×2 scene color grid to OpenRGB / Hue / Yeelight"; color: Qt.rgba(0.84, 0.85, 0.88, 0.68); font.pixelSize: 12; renderType: Text.NativeRendering }
                                    }
                                    GlassSwitch {
                                        checked: Boolean(studio.settings.ambilight_enabled)
                                        onToggled: function(v) { studio.setSetting("ambilight_enabled", v) }
                                    }
                                }
                            }
                        }
                    }

                    /* =========================================================
                       TAB 3: UPDATES, CREATIVE TOOLS, DIAGNOSTICS & FACTORY RESET
                       ========================================================= */
                    Column {
                        width: parent.width
                        spacing: 14
                        visible: sheet.activeTab === "tools"

                        /* Card: Software Updates (GitHub Releases + SHA-256 Verified Install) */
                        Rectangle {
                            id: updatesCard
                            width: parent.width
                            implicitHeight: updCol.implicitHeight + 28
                            radius: 18
                            color: studio.updateAvailable
                                ? Qt.rgba(0.965, 0.808, 0.569, 0.08)
                                : Qt.rgba(1.0, 0.98, 0.94, 0.04)
                            border.width: 1
                            border.color: studio.updateAvailable
                                ? Qt.rgba(0.965, 0.808, 0.569, 0.34)
                                : Qt.rgba(1.0, 0.97, 0.91, 0.11)

                            readonly property string updState: String(studio.updateState.state || "idle")
                            readonly property string updMsg: String(studio.updateState.message || ("Lull v" + studio.appVersion))
                            readonly property string updSummary: String(studio.updateState.summary || "")
                            readonly property string updMethodLabel: String(studio.updateState.install_label || "Installed")
                            readonly property bool updCanInstall: Boolean(studio.updateState.can_auto_install)
                            readonly property bool updIsCommit: String(studio.updateState.update_kind || "") === "commit"
                            readonly property real updProgress: Number(studio.updateState.progress || 0.0)

                            Column {
                                id: updCol
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 12

                                RowLayout {
                                    width: parent.width
                                    spacing: 8
                                    Text {
                                        text: "UPDATES"
                                        color: Qt.rgba(0.965, 0.808, 0.569, 0.82)
                                        font.pixelSize: 11
                                        font.weight: Font.Bold
                                        font.letterSpacing: 1.1
                                        renderType: Text.NativeRendering
                                    }
                                    Item { Layout.fillWidth: true }
                                    Text {
                                        text: "v" + studio.appVersion + " · " + updatesCard.updMethodLabel
                                        color: Qt.rgba(0.84, 0.85, 0.88, 0.62)
                                        font.pixelSize: 11
                                        renderType: Text.NativeRendering
                                    }
                                }

                                RowLayout {
                                    width: parent.width
                                    spacing: 10
                                    Column {
                                        Layout.fillWidth: true
                                        spacing: 3
                                        Text {
                                            text: updatesCard.updMsg
                                            color: updatesCard.updState === "error"
                                                ? "#FFB4B4"
                                                : (studio.updateAvailable ? "#F6CE91" : "#FFFBF2")
                                            font.pixelSize: 14
                                            font.weight: Font.Medium
                                            elide: Text.ElideRight
                                            width: parent.width
                                            renderType: Text.NativeRendering
                                        }
                                        Text {
                                            visible: updatesCard.updSummary.length > 0
                                            text: updatesCard.updSummary
                                            color: Qt.rgba(0.84, 0.85, 0.88, 0.72)
                                            font.pixelSize: 12
                                            wrapMode: Text.Wrap
                                            maximumLineCount: 2
                                            elide: Text.ElideRight
                                            width: parent.width
                                            renderType: Text.NativeRendering
                                        }
                                    }

                                    GlassButton {
                                        text: "Release ↗"
                                        compact: true
                                        subtle: true
                                        visible: studio.updateAvailable && !studio.updateBusy
                                        onClicked: studio.openUpdateUrl()
                                    }

                                    GlassButton {
                                        text: studio.updateBusy ? "Working…" : "Check Now"
                                        compact: true
                                        subtle: true
                                        enabled: !studio.updateBusy
                                        onClicked: studio.checkForUpdates(true)
                                    }

                                    GlassButton {
                                        text: updatesCard.updCanInstall
                                            ? (updatesCard.updIsCommit ? "Pull & Rebuild" : "Download & Install")
                                            : "Open Release"
                                        compact: true
                                        accent: true
                                        visible: studio.updateAvailable && !studio.updateBusy
                                        onClicked: studio.installUpdate()
                                    }
                                }

                                /* Animated Champagne Progress Bar (visible during download / SHA-256 verify / install) */
                                Rectangle {
                                    visible: studio.updateBusy && updatesCard.updProgress > 0.0
                                    width: parent.width
                                    height: 5
                                    radius: 2.5
                                    color: Qt.rgba(1.0, 0.98, 0.94, 0.10)
                                    Rectangle {
                                        width: Math.max(12, parent.width * Math.min(1.0, updatesCard.updProgress))
                                        height: parent.height
                                        radius: parent.radius
                                        color: "#F6CE91"
                                        Behavior on width { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
                                    }
                                }

                                Rectangle { width: parent.width; height: 1; color: Qt.rgba(1.0, 0.97, 0.91, 0.08) }

                                RowLayout {
                                    width: parent.width
                                    spacing: 12
                                    Column {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text { text: "Check for updates automatically"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.Medium; renderType: Text.NativeRendering }
                                        Text { text: "Checks GitHub Releases on launch (SHA-256 verified · honors LULL_OFFLINE=1)"; color: Qt.rgba(0.84, 0.85, 0.88, 0.68); font.pixelSize: 12; renderType: Text.NativeRendering }
                                    }
                                    GlassSwitch {
                                        checked: studio.settings.check_updates !== undefined ? Boolean(studio.settings.check_updates) : true
                                        onToggled: function(v) { studio.setSetting("check_updates", v) }
                                    }
                                }
                            }
                        }

                        Rectangle {
                            width: parent.width
                            implicitHeight: toolCol.implicitHeight + 28
                            radius: 18
                            color: Qt.rgba(1.0, 0.98, 0.94, 0.04)
                            border.width: 1
                            border.color: Qt.rgba(1.0, 0.97, 0.91, 0.11)

                            Column {
                                id: toolCol
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 12

                                Text {
                                    text: "CAPTURE & WORLD LAB"
                                    color: Qt.rgba(0.965, 0.808, 0.569, 0.82)
                                    font.pixelSize: 11
                                    font.weight: Font.Bold
                                    font.letterSpacing: 1.1
                                    renderType: Text.NativeRendering
                                }

                                RowLayout {
                                    width: parent.width
                                    spacing: 10
                                    Column {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text { text: "Capture active world"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.Medium; renderType: Text.NativeRendering }
                                        Text { text: "Saves to ~/Pictures/lull/ (MP4 exports are silent H.264)"; color: Qt.rgba(0.84, 0.85, 0.88, 0.68); font.pixelSize: 12; renderType: Text.NativeRendering }
                                    }
                                    GlassButton { text: "4K PNG"; compact: true; subtle: true; onClicked: studio.exportCapture("png") }
                                    GlassButton { text: "15s MP4"; compact: true; subtle: true; onClicked: studio.exportCapture("mp4") }
                                }

                                Rectangle { width: parent.width; height: 1; color: Qt.rgba(1.0, 0.97, 0.91, 0.08) }

                                RowLayout {
                                    width: parent.width
                                    spacing: 10
                                    Column {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text { text: "World Lab (L)"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.Medium; renderType: Text.NativeRendering }
                                        Text { text: "Live GPU pass timings, shader reload, and A/B split-screen comparison"; color: Qt.rgba(0.84, 0.85, 0.88, 0.68); font.pixelSize: 12; renderType: Text.NativeRendering }
                                    }
                                    GlassButton { text: "Open Lab"; compact: true; accent: true; onClicked: studio.setActiveSheet("lab") }
                                }
                            }
                        }

                        Rectangle {
                            width: parent.width
                            implicitHeight: helpCol.implicitHeight + 28
                            radius: 18
                            color: Qt.rgba(1.0, 0.98, 0.94, 0.04)
                            border.width: 1
                            border.color: Qt.rgba(1.0, 0.97, 0.91, 0.11)

                            Column {
                                id: helpCol
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 12

                                Text {
                                    text: "HELP & TROUBLESHOOTING"
                                    color: Qt.rgba(0.965, 0.808, 0.569, 0.82)
                                    font.pixelSize: 11
                                    font.weight: Font.Bold
                                    font.letterSpacing: 1.1
                                    renderType: Text.NativeRendering
                                }

                                RowLayout {
                                    width: parent.width
                                    spacing: 10
                                    Column {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text { text: "Welcome tour"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.Medium; renderType: Text.NativeRendering }
                                        Text { text: "Replay the interactive 4-step Lull Studio walkthrough"; color: Qt.rgba(0.84, 0.85, 0.88, 0.68); font.pixelSize: 12; renderType: Text.NativeRendering }
                                    }
                                    GlassButton { text: "Start Tour"; compact: true; subtle: true; onClicked: studio.setActiveSheet("tour") }
                                }

                                Rectangle { width: parent.width; height: 1; color: Qt.rgba(1.0, 0.97, 0.91, 0.08) }

                                RowLayout {
                                    width: parent.width
                                    spacing: 10
                                    Column {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text { text: "Keyboard shortcuts"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.Medium; renderType: Text.NativeRendering }
                                        Text { text: "View all navigation, sheet, and canvas keys"; color: Qt.rgba(0.84, 0.85, 0.88, 0.68); font.pixelSize: 12; renderType: Text.NativeRendering }
                                    }
                                    GlassButton { text: "View (?)"; compact: true; subtle: true; onClicked: studio.setActiveSheet("shortcuts") }
                                }

                                Rectangle { width: parent.width; height: 1; color: Qt.rgba(1.0, 0.97, 0.91, 0.08) }

                                RowLayout {
                                    width: parent.width
                                    spacing: 10
                                    Column {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text { text: "Copy scrubbed diagnostics"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.Medium; renderType: Text.NativeRendering }
                                        Text { text: "Anonymized report safe for bug reports (redacts paths, IPs & location)"; color: Qt.rgba(0.84, 0.85, 0.88, 0.68); font.pixelSize: 12; renderType: Text.NativeRendering }
                                    }
                                    GlassButton { text: "Copy Report"; compact: true; subtle: true; onClicked: studio.copyDiagnostics() }
                                }

                                Rectangle { width: parent.width; height: 1; color: Qt.rgba(1.0, 0.97, 0.91, 0.08) }

                                RowLayout {
                                    width: parent.width
                                    spacing: 10
                                    Column {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text { text: "Reset all preferences"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.Medium; renderType: Text.NativeRendering }
                                        Text {
                                            text: sheet.confirmingReset
                                                ? "Custom worlds in ~/.config/lull/worlds/ stay safe. Confirm?"
                                                : "Restores factory settings while keeping custom worlds intact"
                                            color: sheet.confirmingReset ? "#FFB4B4" : Qt.rgba(0.84, 0.85, 0.88, 0.68)
                                            font.pixelSize: 12
                                            renderType: Text.NativeRendering
                                        }
                                    }
                                    GlassButton {
                                        text: "Cancel"
                                        compact: true
                                        subtle: true
                                        visible: sheet.confirmingReset
                                        onClicked: sheet.confirmingReset = false
                                    }
                                    GlassButton {
                                        text: sheet.confirmingReset ? "Confirm Reset" : "Reset…"
                                        compact: true
                                        destructive: true
                                        onClicked: {
                                            if (sheet.confirmingReset) {
                                                sheet.confirmingReset = false
                                                studio.resetAllPreferences()
                                            } else {
                                                sheet.confirmingReset = true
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
