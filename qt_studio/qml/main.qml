import QtQuick
import QtQuick.Layouts
import LullStudio 1.0
import "components"
import "sheets"

Window {
    id: win
    width: initialWidth
    height: initialHeight
    minimumWidth: 640
    minimumHeight: 400
    visible: false /* shown cleanly by main.cpp after geometry/fullscreen state is applied */
    color: "#08090D"
    title: "Lull"

    property bool dockAwake: true
    property bool showMetrics: initialShowMetrics
    property bool dockHovered: false

    readonly property bool alwaysShowDock: Boolean(studio.settings.always_show_dock)
    readonly property bool hideRestingHandle: Boolean(studio.settings.hide_resting_handle)
    readonly property bool reducedTrans: Boolean(studio.settings.reduced_transparency)
    readonly property bool anySheetOpen: studio.activeSheet.length > 0
    readonly property bool pointerOverChrome: dockHovered || worldsSheet.hovered || soundSheet.hovered
        || lookSheet.hovered || settingsSheet.hovered || labSheet.hovered || paletteSheet.hovered || shortcutsSheet.hovered

    readonly property bool shouldShowDock: !studio.zenMode
        && studio.activeSheet !== "worlds"
        && studio.activeSheet !== "settings"
        && studio.activeSheet !== "palette"
        && studio.activeSheet !== "shortcuts"
        && (dockAwake || alwaysShowDock || anySheetOpen)

    readonly property bool shouldShowWhisper: !studio.zenMode
        && studio.activeSheet !== "settings"
        && studio.activeSheet !== "palette"
        && studio.activeSheet !== "shortcuts"
        && (dockAwake || alwaysShowDock || anySheetOpen)

    readonly property bool anyGlassVisible: dockSpring.value > 0.01
        || whisperSpring.value > 0.01
        || worldsSheet.visible
        || soundSheet.visible
        || lookSheet.visible
        || settingsSheet.visible
        || labSheet.visible
        || paletteSheet.visible
        || shortcutsSheet.visible
        || mediaSpring.value > 0.01
        || toastSpring.value > 0.01
        || metricsSpring.value > 0.01
        || studio.showWelcome

    readonly property real handleOpacity: (!studio.zenMode && !anySheetOpen && !hideRestingHandle && !alwaysShowDock)
        ? (1.0 - Math.min(1.0, dockSpring.value * 1.6))
        : 0.0

    function wakeDock() {
        if (studio.zenMode) return
        dockAwake = true
        idleHideTimer.restart()
    }

    Connections {
        target: windowActivity
        function onPointerActivity(x, y) {
            win.wakeDock()
            if (win.width > 0 && win.height > 0) {
                lullCanvas.setPointerNorm(x / win.width, y / win.height)
            }
        }
        function onUserActivity() {
            win.wakeDock()
        }
    }

    Connections {
        target: springClock
        function onFrameTick(dtSeconds, frameIndex) {
            lullCanvas.tickFrame(frameIndex)
        }
        function onPausedChanged() {
            lullCanvas.paused = springClock.paused
        }
    }

    Timer {
        id: idleHideTimer
        interval: 4000
        running: true
        repeat: false
        onTriggered: {
            if (!win.anySheetOpen && !win.pointerOverChrome && !win.alwaysShowDock) {
                win.dockAwake = false
            }
        }
    }

    /* ========= 144 Hz Analytical Springs ========= */
    SpringValue {
        id: dockSpring
        target: win.shouldShowDock ? 1.0 : 0.0
        stiffness: 360
        dampingRatio: 0.87
    }

    SpringValue {
        id: whisperSpring
        target: win.shouldShowWhisper ? 1.0 : 0.0
        stiffness: 380
        dampingRatio: 0.90
    }

    SpringValue {
        id: mediaSpring
        target: studio.mediaVisible ? 1.0 : 0.0
        stiffness: 340
        dampingRatio: 0.90
    }

    SpringValue {
        id: toastSpring
        target: studio.toastText.length > 0 ? 1.0 : 0.0
        stiffness: 420
        dampingRatio: 0.88
    }

    SpringValue {
        id: metricsSpring
        target: win.showMetrics ? 1.0 : 0.0
        stiffness: 420
        dampingRatio: 0.90
    }

    SpringValue { id: dockPillX; stiffness: 520; dampingRatio: 0.84 }
    SpringValue { id: dockPillW; stiffness: 520; dampingRatio: 0.84 }
    SpringValue { id: dockPillAlpha; target: (studio.activeSheet === "worlds" || studio.activeSheet === "sound" || studio.activeSheet === "look" || studio.activeSheet === "settings") ? 1.0 : 0.0; stiffness: 460; dampingRatio: 0.88 }

    function syncDockCapsule() {
        var b = studio.activeSheet === "worlds" ? btnWorlds
              : studio.activeSheet === "sound" ? btnSound
              : studio.activeSheet === "look" ? btnLook
              : studio.activeSheet === "settings" ? btnSettings
              : null
        if (b) {
            dockPillX.target = b.x
            dockPillW.target = b.width
        }
    }

    Connections {
        target: studio
        function onActiveSheetChanged() {
            win.syncDockCapsule()
            if (!win.anySheetOpen) {
                idleHideTimer.restart()
                Qt.callLater(function() { keyScope.forceActiveFocus() })
            }
        }
    }

    /* Global keyboard shortcuts (never steals keys when a TextInput has focus) */
    Item {
        id: keyScope
        anchors.fill: parent
        focus: true
        Keys.onPressed: function(event) {
            var ctrl = Boolean(event.modifiers & Qt.ControlModifier)
            if (event.key === Qt.Key_Escape) {
                if (win.anySheetOpen) {
                    studio.closeSheets()
                    keyScope.forceActiveFocus()
                    event.accepted = true
                } else if (studio.zenMode) {
                    studio.setZenMode(false)
                    event.accepted = true
                }
                return
            }
            if (ctrl && event.key === Qt.Key_K) {
                studio.toggleSheet("palette")
                event.accepted = true
                return
            }
            if (ctrl && event.key === Qt.Key_Comma) {
                studio.toggleSheet("settings")
                event.accepted = true
                return
            }
            if (event.key === Qt.Key_F11) {
                studio.toggleFullscreen()
                event.accepted = true
                return
            }
            if (event.key === Qt.Key_F1) {
                studio.toggleSheet("shortcuts")
                event.accepted = true
                return
            }

            /* Respect active TextInput (Search / Palette) */
            if (win.activeFocusItem && win.activeFocusItem.hasOwnProperty("cursorPosition")) {
                return
            }

            if (event.key === Qt.Key_G) { studio.toggleSheet("worlds"); event.accepted = true }
            else if (event.key === Qt.Key_A) { studio.toggleSheet("sound"); event.accepted = true }
            else if (event.key === Qt.Key_C) { studio.toggleSheet("look"); event.accepted = true }
            else if (event.key === Qt.Key_L) { studio.toggleSheet("lab"); event.accepted = true }
            else if (event.key === Qt.Key_Slash) { studio.toggleSheet("palette"); event.accepted = true }
            else if (event.key === Qt.Key_Question) { studio.toggleSheet("shortcuts"); event.accepted = true }
            else if (event.key === Qt.Key_H) { studio.toggleZen(); event.accepted = true }
            else if (event.key === Qt.Key_F) { studio.toggleFullscreen(); event.accepted = true }
            else if (event.key === Qt.Key_S) { studio.toggleFavorite(studio.activeWorldId); event.accepted = true }
            else if (event.key === Qt.Key_R) { studio.reloadShaders(); event.accepted = true }
            else if (event.key === Qt.Key_M) { win.showMetrics = !win.showMetrics; event.accepted = true }
            else if (event.key === Qt.Key_Right) { studio.stepWorld(1); event.accepted = true }
            else if (event.key === Qt.Key_Left) { studio.stepWorld(-1); event.accepted = true }
        }
    }

    /* =========================================================================
       1. Full-Bleed OpenGL 4.6 Living Canvas (liblull_engine.so)
       ========================================================================= */
    LullCanvas {
        id: lullCanvas
        objectName: "lullCanvas"
        anchors.fill: parent
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        onPressed: function(mouse) {
            win.wakeDock()
            if (win.anySheetOpen) {
                studio.closeSheets()
                keyScope.forceActiveFocus()
                return
            }
            if (Boolean(studio.settings.touch_canvas !== undefined ? studio.settings.touch_canvas : true)) {
                lullCanvas.touchCanvas(mouse.x / Math.max(1, win.width), mouse.y / Math.max(1, win.height), 0.95, true)
            }
        }
        onPositionChanged: function(mouse) {
            if (pressed && !win.anySheetOpen && Boolean(studio.settings.touch_canvas !== undefined ? studio.settings.touch_canvas : true)) {
                lullCanvas.touchCanvas(mouse.x / Math.max(1, win.width), mouse.y / Math.max(1, win.height), 0.55, true)
            }
        }
        onReleased: function(mouse) {
            lullCanvas.touchCanvas(mouse.x / Math.max(1, win.width), mouse.y / Math.max(1, win.height), 0.0, false)
        }
    }

    /* =========================================================================
       2. Shared 2-Stage Kawase Optical Blur Pyramid (OFF when no glass visible!)
       ========================================================================= */
    ShaderEffectSource {
        id: sharpSceneTex
        sourceItem: lullCanvas
        live: win.anyGlassVisible && !win.reducedTrans && !springClock.paused
        hideSource: false
        smooth: true
        visible: false
    }

    ShaderEffect {
        id: blurPass1
        width: Math.max(64, Math.round(win.width * 0.25))
        height: Math.max(64, Math.round(win.height * 0.25))
        visible: false
        property var u_Source: sharpSceneTex
        property size u_TexelSize: Qt.size(1.0 / width, 1.0 / height)
        property real u_Radius: 1.8
        fragmentShader: shaderDirUrl + "/kawase_blur.frag.qsb"
    }

    ShaderEffectSource {
        id: blurPass1Tex
        sourceItem: blurPass1
        live: win.anyGlassVisible && !win.reducedTrans && !springClock.paused
        smooth: true
        visible: false
    }

    ShaderEffect {
        id: blurPass2
        width: Math.max(48, Math.round(win.width * 0.125))
        height: Math.max(48, Math.round(win.height * 0.125))
        visible: false
        property var u_Source: blurPass1Tex
        property size u_TexelSize: Qt.size(1.0 / width, 1.0 / height)
        property real u_Radius: 2.2
        fragmentShader: shaderDirUrl + "/kawase_blur.frag.qsb"
    }

    ShaderEffectSource {
        id: sharedBlurTex
        sourceItem: blurPass2
        live: win.anyGlassVisible && !win.reducedTrans && !springClock.paused
        smooth: true
        visible: false
    }

    /* =========================================================================
       3. Collision-Free World Whisper Pill + Animated Favorite Star
       ========================================================================= */
    Item {
        id: whisperBox
        width: whisperRow.implicitWidth + 24
        height: 38
        x: studio.effectiveClockZone === "center" ? 20 : Math.round((win.width - width) * 0.5)
        y: 18 - (1.0 - whisperSpring.value) * 10
        opacity: Math.max(0.0, Math.min(1.0, whisperSpring.value))
        visible: opacity > 0.01

        LiquidGlass {
            anchors.fill: parent
            blurSource: sharedBlurTex
            sharpSource: sharpSceneTex
            sceneWidth: win.width
            sceneHeight: win.height
            originX: whisperBox.x
            originY: whisperBox.y
            glassRadius: 19
            shadowPad: 36
            tintColor: Qt.rgba(0.063, 0.078, 0.110, 0.44)
            refractStrength: 3.5
            shadowStrength: 0.65
            reducedTransparency: win.reducedTrans
        }

        Row {
            id: whisperRow
            anchors.centerIn: parent
            spacing: 8

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: studio.activeWorldName
                color: "#FFFBF2"
                font.pixelSize: 13
                font.weight: Font.DemiBold
                renderType: Text.NativeRendering
            }

            GlassStarButton {
                anchors.verticalCenter: parent.verticalCenter
                buttonSize: 26
                starred: studio.activeWorldFavorite
                onClicked: studio.toggleFavorite(studio.activeWorldId)
            }
        }
    }

    /* =========================================================================
       4. Top-Right Status Pills (Focus Timer / Auto-Idle Snooze — ONLY when active!)
       ========================================================================= */
    Row {
        id: statusPills
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: 18
        anchors.rightMargin: 18
        spacing: 8
        visible: studio.focusActive || studio.snoozeActive

        GlassButton {
            visible: studio.focusActive
            text: studio.focusLabel
            compact: true
            accent: true
            onClicked: studio.setFocusTimer(0)
        }

        GlassButton {
            visible: studio.snoozeActive
            text: studio.snoozeLabel
            compact: true
            accent: true
            onClicked: studio.applySnooze("off")
        }
    }

    /* =========================================================================
       5. Guaranteed-Contrast Bottom-Left Liquid Glass Media Pill
       ========================================================================= */
    Item {
        id: mediaPill
        width: Math.min(280, Math.max(210, mediaCol.implicitWidth + 28))
        height: 54
        x: 20 - (1.0 - mediaSpring.value) * 24
        y: win.height - height - 22
        opacity: Math.max(0.0, Math.min(1.0, mediaSpring.value))
        visible: opacity > 0.01

        LiquidGlass {
            anchors.fill: parent
            blurSource: sharedBlurTex
            sharpSource: sharpSceneTex
            sceneWidth: win.width
            sceneHeight: win.height
            originX: mediaPill.x
            originY: mediaPill.y
            glassRadius: 16
            shadowPad: 38
            tintColor: Qt.rgba(0.063, 0.078, 0.110, 0.56)
            refractStrength: 3.6
            shadowStrength: 0.78
            reducedTransparency: win.reducedTrans
        }

        Column {
            id: mediaCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            spacing: 2

            Text {
                text: studio.mediaTitle
                color: "#FFFBF2"
                font.pixelSize: 13
                font.weight: Font.DemiBold
                elide: Text.ElideRight
                width: parent.width
                renderType: Text.NativeRendering
            }
            Text {
                text: studio.mediaArtist
                color: Qt.rgba(0.84, 0.85, 0.88, 0.78)
                font.pixelSize: 11
                elide: Text.ElideRight
                width: parent.width
                visible: text.length > 0
                renderType: Text.NativeRendering
            }
        }
    }

    /* =========================================================================
       6. Non-Intrusive First-Run Welcome Whisper (only on first run or --tour)
       ========================================================================= */
    Item {
        id: welcomePill
        width: Math.min(win.width - 48, welcomeRow.implicitWidth + 32)
        height: 62
        x: Math.round((win.width - width) * 0.5)
        y: win.height - height - 88
        visible: studio.showWelcome && !studio.zenMode && !win.anySheetOpen

        LiquidGlass {
            anchors.fill: parent
            blurSource: sharedBlurTex
            sharpSource: sharpSceneTex
            sceneWidth: win.width
            sceneHeight: win.height
            originX: welcomePill.x
            originY: welcomePill.y
            glassRadius: 20
            shadowPad: 44
            tintColor: Qt.rgba(0.063, 0.078, 0.110, 0.62)
            refractStrength: 4.0
            reducedTransparency: win.reducedTrans
        }

        RowLayout {
            id: welcomeRow
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 14
            spacing: 12

            Column {
                spacing: 2
                Text { text: "Welcome to Lull"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.DemiBold; renderType: Text.NativeRendering }
                Text { text: "24 living worlds & gentle soundscapes. Move the pointer anytime for controls."; color: "#D5D7DF"; font.pixelSize: 12; renderType: Text.NativeRendering }
            }

            GlassButton {
                text: "Explore Worlds"
                compact: true
                accent: true
                onClicked: { studio.dismissWelcome(); studio.setActiveSheet("worlds") }
            }
            GlassButton {
                text: "Play Sound"
                compact: true
                subtle: true
                onClicked: { studio.dismissWelcome(); studio.setSetting("sound_enabled", true) }
            }
            GlassButton {
                text: "×"
                compact: true
                horizontalPadding: 10
                onClicked: studio.dismissWelcome()
            }
        }
    }

    /* =========================================================================
       7. Calm Stationary Bottom Resting Handle (morphs seamlessly into dock!)
       ========================================================================= */
    Item {
        id: restingHandleArea
        width: 140
        height: 40
        x: Math.round((win.width - width) * 0.5)
        y: win.height - height - 4
        visible: win.handleOpacity > 0.02

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 10
            width: 76
            height: 5
            radius: 2.5
            color: Qt.rgba(1.0, 0.98, 0.94, 0.36 * win.handleOpacity)
            border.width: 1
            border.color: Qt.rgba(1.0, 0.98, 0.94, 0.22 * win.handleOpacity)
        }

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onEntered: win.wakeDock()
            onClicked: win.wakeDock()
        }
    }

    /* =========================================================================
       8. Auto-Hiding Morphing Liquid Glass Floating Dock
          (4 Calm Verbs: Worlds · Sound · Look · Settings + Quick Jump · Fullscreen · Zen)
       ========================================================================= */
    Item {
        id: dockShell
        readonly property real fullW: dockRow.implicitWidth + 16
        readonly property real fullH: 52
        readonly property real t: Math.max(0.0, Math.min(1.0, dockSpring.value))

        width: 76 + (fullW - 76) * t
        height: 10 + (fullH - 10) * t
        x: Math.round((win.width - width) * 0.5)
        y: win.height - height - (10 + 14 * t)
        opacity: Math.max(0.0, Math.min(1.0, dockSpring.value * 1.35))
        visible: dockSpring.value > 0.02

        LiquidGlass {
            anchors.fill: parent
            blurSource: sharedBlurTex
            sharpSource: sharpSceneTex
            sceneWidth: win.width
            sceneHeight: win.height
            originX: dockShell.x
            originY: dockShell.y
            glassRadius: height * 0.5
            shadowPad: 46
            tintColor: Qt.rgba(0.063, 0.078, 0.110, 0.48)
            borderColor: Qt.rgba(1.0, 0.97, 0.91, 0.28)
            refractStrength: 4.8
            shadowStrength: 0.85
            reducedTransparency: win.reducedTrans
        }

        HoverHandler {
            onHoveredChanged: {
                win.dockHovered = hovered
                if (hovered) win.wakeDock()
            }
        }

        Item {
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            opacity: Math.max(0.0, Math.min(1.0, (dockSpring.value - 0.35) / 0.65))
            clip: true

            /* Gliding active champagne glass pill */
            Rectangle {
                x: dockPillX.value
                y: Math.round((parent.height - 38) * 0.5)
                width: Math.max(40, dockPillW.value)
                height: 38
                radius: 19
                opacity: dockPillAlpha.value
                visible: opacity > 0.02
                color: Qt.rgba(0.965, 0.808, 0.569, 0.20)
                border.width: 1
                border.color: Qt.rgba(0.965, 0.808, 0.569, 0.44)
            }

            Row {
                id: dockRow
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4

                GlassButton {
                    id: btnWorlds
                    text: "Worlds"
                    active: studio.activeSheet === "worlds"
                    onClicked: studio.toggleSheet("worlds")
                }
                GlassButton {
                    id: btnSound
                    text: "Sound"
                    active: studio.activeSheet === "sound"
                    onClicked: studio.toggleSheet("sound")
                }
                GlassButton {
                    id: btnLook
                    text: "Look"
                    active: studio.activeSheet === "look"
                    onClicked: studio.toggleSheet("look")
                }
                GlassButton {
                    id: btnSettings
                    text: "Settings"
                    active: studio.activeSheet === "settings"
                    onClicked: studio.toggleSheet("settings")
                }

                Rectangle {
                    width: 1
                    height: 22
                    anchors.verticalCenter: parent.verticalCenter
                    color: Qt.rgba(1.0, 0.97, 0.91, 0.16)
                }

                GlassButton {
                    text: "⌕"
                    horizontalPadding: 11
                    fontSize: 16
                    onClicked: studio.toggleSheet("palette")
                }
                GlassButton {
                    text: "⛶"
                    horizontalPadding: 11
                    fontSize: 15
                    onClicked: studio.toggleFullscreen()
                }
                GlassButton {
                    text: "◌"
                    horizontalPadding: 11
                    fontSize: 15
                    onClicked: studio.toggleZen()
                }
            }
        }
    }

    /* =========================================================================
       9. Transient Warm Optical Liquid Glass Sheets (Only one open at a time)
       ========================================================================= */
    WorldsSheet {
        id: worldsSheet
        blurSource: sharedBlurTex
        sharpSource: sharpSceneTex
        sceneWidth: win.width
        sceneHeight: win.height
        isOpen: studio.activeSheet === "worlds"
        reducedTransparency: win.reducedTrans
    }

    SoundSheet {
        id: soundSheet
        blurSource: sharedBlurTex
        sharpSource: sharpSceneTex
        sceneWidth: win.width
        sceneHeight: win.height
        isOpen: studio.activeSheet === "sound"
        reducedTransparency: win.reducedTrans
    }

    LookSheet {
        id: lookSheet
        blurSource: sharedBlurTex
        sharpSource: sharpSceneTex
        sceneWidth: win.width
        sceneHeight: win.height
        isOpen: studio.activeSheet === "look"
        reducedTransparency: win.reducedTrans
    }

    LabSheet {
        id: labSheet
        blurSource: sharedBlurTex
        sharpSource: sharpSceneTex
        sceneWidth: win.width
        sceneHeight: win.height
        isOpen: studio.activeSheet === "lab"
        reducedTransparency: win.reducedTrans
    }

    SettingsSheet {
        id: settingsSheet
        blurSource: sharedBlurTex
        sharpSource: sharpSceneTex
        sceneWidth: win.width
        sceneHeight: win.height
        isOpen: studio.activeSheet === "settings"
        reducedTransparency: win.reducedTrans
    }

    PaletteSheet {
        id: paletteSheet
        blurSource: sharedBlurTex
        sharpSource: sharpSceneTex
        sceneWidth: win.width
        sceneHeight: win.height
        isOpen: studio.activeSheet === "palette"
        reducedTransparency: win.reducedTrans
    }

    ShortcutsSheet {
        id: shortcutsSheet
        blurSource: sharedBlurTex
        sharpSource: sharpSceneTex
        sceneWidth: win.width
        sceneHeight: win.height
        isOpen: studio.activeSheet === "shortcuts"
        reducedTransparency: win.reducedTrans
    }

    /* =========================================================================
       10. Optional Subtle Toast Notification Pill & Performance Metrics Pill (M)
       ========================================================================= */
    Item {
        id: toastPill
        width: toastLbl.implicitWidth + 32
        height: 36
        x: Math.round((win.width - width) * 0.5)
        y: 66 - (1.0 - toastSpring.value) * 10
        opacity: Math.max(0.0, Math.min(1.0, toastSpring.value))
        visible: opacity > 0.01

        LiquidGlass {
            anchors.fill: parent
            blurSource: sharedBlurTex
            sharpSource: sharpSceneTex
            sceneWidth: win.width
            sceneHeight: win.height
            originX: toastPill.x
            originY: toastPill.y
            glassRadius: 18
            shadowPad: 36
            tintColor: Qt.rgba(0.063, 0.078, 0.110, 0.68)
            borderColor: Qt.rgba(0.965, 0.808, 0.569, 0.42)
            refractStrength: 3.2
            reducedTransparency: win.reducedTrans
        }

        Text {
            id: toastLbl
            anchors.centerIn: parent
            text: studio.toastText
            color: "#F6CE91"
            font.pixelSize: 13
            font.weight: Font.Medium
            renderType: Text.NativeRendering
        }
    }

    Item {
        id: metricsPanel
        width: Math.min(372, win.width - 40)
        height: 144
        x: win.width - width - 20 + (1.0 - metricsSpring.value) * 28
        y: 64
        opacity: Math.max(0.0, Math.min(1.0, metricsSpring.value))
        visible: opacity > 0.01

        LiquidGlass {
            anchors.fill: parent
            blurSource: sharedBlurTex
            sharpSource: sharpSceneTex
            sceneWidth: win.width
            sceneHeight: win.height
            originX: metricsPanel.x
            originY: metricsPanel.y
            glassRadius: 20
            shadowPad: 44
            tintColor: Qt.rgba(0.063, 0.078, 0.110, 0.68)
            refractStrength: 3.8
            reducedTransparency: win.reducedTrans
        }

        Column {
            anchors.fill: parent
            anchors.margins: 14
            spacing: 5

            Text {
                text: "LULL STUDIO · QT 6 QUICK 144 HZ"
                color: "#F6CE91"; font.pixelSize: 11; font.weight: Font.Bold; font.letterSpacing: 1.0; renderType: Text.NativeRendering
            }
            Text {
                text: "GL: " + String((studio.engineStatus || ({})).gl_version || "initializing…")
                color: "#FFFBF2"; font.family: "JetBrains Mono"; font.pixelSize: 12; elide: Text.ElideRight; width: parent.width; renderType: Text.NativeRendering
            }
            Text {
                text: "UI Present: " + springClock.presentFps.toFixed(1) + " Hz  (p50 " + springClock.p50Ms.toFixed(2) + " / p95 " + springClock.p95Ms.toFixed(2) + " ms)"
                color: "#FFFBF2"; font.family: "JetBrains Mono"; font.pixelSize: 12; renderType: Text.NativeRendering
            }
            Text {
                text: "World (" + String(studio.settings.pacing || "whisper") + "): " + lullCanvas.worldFps.toFixed(1) + " fps · GPU " + Number((studio.engineStatus || ({})).gpu_ms || 0).toFixed(2) + " ms"
                color: "#D5D7DF"; font.family: "JetBrains Mono"; font.pixelSize: 12; renderType: Text.NativeRendering
            }
            Text {
                text: "Analytic Springs: " + springClock.springStepsPerSec.toFixed(1) + " steps/s  (active: " + springClock.activeSprings + ")"
                color: "#D5D7DF"; font.family: "JetBrains Mono"; font.pixelSize: 12; renderType: Text.NativeRendering
            }
        }
    }
}
