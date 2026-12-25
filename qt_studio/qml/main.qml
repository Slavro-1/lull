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
    property bool pointerIdle: false
    property bool showMetrics: initialShowMetrics
    property bool dockHovered: false
    property bool zenEdgeHovered: false
    property bool zenPillHovered: false

    property double lastEscUnwindMs: 0
    readonly property int escExitGuardMs: 700

    property var tooltipAnchor: null
    property var tooltipEdge: null

    readonly property bool alwaysShowDock: Boolean(studio.settings.always_show_dock)
    readonly property bool hideRestingHandle: Boolean(studio.settings.hide_resting_handle)
    readonly property bool reducedTrans: Boolean(studio.effectiveReducedTransparency)
    readonly property bool anySheetOpen: studio.activeSheet.length > 0
    readonly property bool showZenRecovery: studio.zenMode && (zenEdgeHovered || zenPillHovered)
    readonly property bool pointerOverChrome: (dockShell.visible && dockHovered)
        || (nowPlayingCard.visible && nowPlayingCard.hovered)
        || (worldsSheet.visible && worldsSheet.hovered)
        || (soundSheet.visible && soundSheet.hovered)
        || (lookSheet.visible && lookSheet.hovered)
        || (focusSheet.visible && focusSheet.hovered)
        || (settingsSheet.visible && settingsSheet.hovered)
        || (labSheet.visible && labSheet.hovered)
        || (paletteSheet.visible && paletteSheet.hovered)
        || (shortcutsSheet.visible && shortcutsSheet.hovered)
        || (tourSheet.visible && tourSheet.hovered)

    readonly property bool shouldShowDock: !studio.zenMode
        && studio.activeSheet !== "worlds"
        && studio.activeSheet !== "settings"
        && studio.activeSheet !== "palette"
        && studio.activeSheet !== "shortcuts"
        && studio.activeSheet !== "tour"
        && (dockAwake || alwaysShowDock || anySheetOpen)

    readonly property bool shouldShowWhisper: !studio.zenMode
        && studio.activeSheet !== "settings"
        && studio.activeSheet !== "palette"
        && studio.activeSheet !== "shortcuts"
        && studio.activeSheet !== "tour"
        && (dockAwake || alwaysShowDock || anySheetOpen)

    readonly property bool shouldHideCursor: win.active
        && (studio.fullscreen || studio.zenMode)
        && win.pointerIdle
        && !win.anySheetOpen
        && !win.pointerOverChrome

    onShouldHideCursorChanged: studio.setCursorHidden(shouldHideCursor)

    readonly property bool anyGlassVisible: dockSpring.value > 0.01
        || whisperSpring.value > 0.01
        || dockTooltip.visible
        || zenRecoveryPill.visible
        || worldsSheet.visible
        || soundSheet.visible
        || lookSheet.visible
        || focusSheet.visible
        || settingsSheet.visible
        || labSheet.visible
        || paletteSheet.visible
        || shortcutsSheet.visible
        || tourSheet.visible
        || nowPlayingCard.visible
        || toastSpring.value > 0.01
        || metricsSpring.value > 0.01

    readonly property real handleOpacity: (!studio.zenMode && !anySheetOpen && !hideRestingHandle && !alwaysShowDock)
        ? (1.0 - Math.min(1.0, dockSpring.value * 1.6))
        : 0.0

    function wakeDock() {
        if (studio.zenMode) return
        dockAwake = true
        idleHideTimer.restart()
    }

    function notifyEscUnwind() {
        lastEscUnwindMs = Date.now()
    }

    function handleEscape(isAutoRepeat) {
        if (isAutoRepeat) return
        dismissTooltip()
        if (studio.activeSheet === "tour") {
            tourSheet.finishTour()
            notifyEscUnwind()
            keyScope.forceActiveFocus()
            return
        }
        if (win.anySheetOpen) {
            studio.closeSheets()
            notifyEscUnwind()
            keyScope.forceActiveFocus()
            return
        }
        if (studio.zenMode) {
            studio.setZenMode(false)
            notifyEscUnwind()
            win.wakeDock()
            return
        }
        if (win.showMetrics) {
            win.showMetrics = false
            notifyEscUnwind()
            return
        }
        if (studio.fullscreen) {
            studio.exitFullscreen()
            notifyEscUnwind()
            return
        }
        var now = Date.now()
        if (lastEscUnwindMs > 0 && (now - lastEscUnwindMs) < escExitGuardMs) {
            studio.showNotice("Press Esc again or Q to close", 2000)
            return
        }
        studio.quitApp()
    }

    function syncTooltipAnchor() {
        if (!tooltipAnchor) return
        var pt = tooltipAnchor.mapToItem(keyScope, tooltipAnchor.width * 0.5, 0)
        var edge = tooltipEdge || tooltipAnchor
        var edgePt = edge.mapToItem(keyScope, 0, dockTooltip.placement === "below" ? edge.height : 0)
        dockTooltip.anchorCenterX = pt.x
        dockTooltip.anchorY = edgePt.y
    }

    function requestTooltip(targetItem, edgeItem, label, shortcut, placement) {
        if (!label || label.length === 0) return
        tooltipHideTimer.stop()
        tooltipAnchor = targetItem
        tooltipEdge = edgeItem || targetItem
        dockTooltip.label = label
        dockTooltip.shortcut = shortcut || ""
        dockTooltip.placement = placement || "above"
        syncTooltipAnchor()
        if (dockTooltip.shown) {
            tooltipShowTimer.stop()
        } else {
            tooltipShowTimer.restart()
        }
    }

    function clearTooltip(targetItem) {
        if (tooltipAnchor !== targetItem) return
        tooltipShowTimer.stop()
        tooltipHideTimer.restart()
    }

    function dismissTooltip() {
        tooltipShowTimer.stop()
        tooltipHideTimer.stop()
        dockTooltip.shown = false
        tooltipAnchor = null
        tooltipEdge = null
    }

    onShouldShowDockChanged: {
        if (!shouldShowDock && tooltipEdge === dockShell) dismissTooltip()
    }

    onWidthChanged: syncTooltipAnchor()
    onHeightChanged: syncTooltipAnchor()

    Connections {
        target: windowActivity
        function onPointerActivity(x, y) {
            win.pointerIdle = false
            cursorIdleTimer.restart()
            if (studio.zenMode) {
                if (y >= win.height - 68) {
                    zenHideGrace.stop()
                    win.zenEdgeHovered = true
                } else if (win.zenEdgeHovered && !win.zenPillHovered) {
                    zenHideGrace.restart()
                }
            } else {
                win.wakeDock()
            }
            if (win.width > 0 && win.height > 0) {
                lullCanvas.setPointerNorm(x / win.width, 1.0 - y / win.height)
            }
        }
        function onUserActivity() {
            win.pointerIdle = false
            cursorIdleTimer.restart()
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

    Connections {
        target: studio
        function onFullscreenChanged() {
            if (studio.fullscreen) {
                cursorIdleTimer.restart()
                idleHideTimer.restart()
            } else {
                win.pointerIdle = false
            }
        }
        function onZenModeChanged() {
            if (studio.zenMode) {
                cursorIdleTimer.restart()
            } else {
                win.pointerIdle = false
            }
        }
    }

    Timer {
        id: cursorIdleTimer
        interval: 4000
        running: !studioSoftwareFallback
        onTriggered: win.pointerIdle = true
    }

    Timer {
        id: idleHideTimer
        interval: 7000
        running: true
        repeat: false
        onTriggered: {
            if (!win.anySheetOpen && !win.pointerOverChrome && !win.alwaysShowDock) {
                win.dockAwake = false
                win.pointerIdle = true
            }
        }
    }

    Timer {
        id: tooltipShowTimer
        interval: 220
        repeat: false
        onTriggered: {
            if (win.tooltipAnchor) {
                win.syncTooltipAnchor()
                dockTooltip.shown = true
            }
        }
    }

    Timer {
        id: tooltipHideTimer
        interval: 95
        repeat: false
        onTriggered: {
            dockTooltip.shown = false
            win.tooltipAnchor = null
            win.tooltipEdge = null
        }
    }

    Timer {
        id: zenHideGrace
        interval: 260
        repeat: false
        onTriggered: {
            if (!win.zenPillHovered) win.zenEdgeHovered = false
        }
    }

    /* Global window shortcuts that always work (even while a TextInput has focus) */
    Shortcut {
        sequence: "Ctrl+Q"
        context: Qt.WindowShortcut
        onActivated: studio.quitApp()
    }
    Shortcut {
        sequence: "Ctrl+K"
        context: Qt.WindowShortcut
        onActivated: studio.toggleSheet("palette")
    }
    Shortcut {
        sequence: "Ctrl+,"
        context: Qt.WindowShortcut
        onActivated: studio.toggleSheet("settings")
    }
    Shortcut {
        sequence: "F11"
        context: Qt.WindowShortcut
        onActivated: studio.toggleFullscreen()
    }
    Shortcut {
        sequence: "F1"
        context: Qt.WindowShortcut
        onActivated: studio.toggleSheet("shortcuts")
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
        id: zenRecoverySpring
        target: win.showZenRecovery ? 1.0 : 0.0
        stiffness: 420
        dampingRatio: 0.86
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
    SpringValue { id: dockPillAlpha; target: (studio.activeSheet === "worlds" || studio.activeSheet === "sound" || studio.activeSheet === "look" || studio.activeSheet === "focus" || studio.activeSheet === "settings") ? 1.0 : 0.0; stiffness: 460; dampingRatio: 0.88 }

    function syncDockCapsule() {
        var b = studio.activeSheet === "worlds" ? btnWorlds
              : studio.activeSheet === "sound" ? btnSound
              : studio.activeSheet === "look" ? btnLook
              : studio.activeSheet === "focus" ? btnFocus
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
            win.dismissTooltip()
            if (!win.anySheetOpen) {
                idleHideTimer.restart()
                Qt.callLater(function() { keyScope.forceActiveFocus() })
            }
        }
        function onZenModeChanged() {
            win.zenEdgeHovered = false
            win.zenPillHovered = false
            zenHideGrace.stop()
            if (!studio.zenMode) {
                win.wakeDock()
            } else {
                win.dismissTooltip()
            }
        }
    }

    Item {
        id: glFallbackCard
        visible: !studio.glReady
        width: Math.min(520, win.width - 48)
        height: glFallbackCol.implicitHeight + 44
        x: Math.round((win.width - width) * 0.5)
        y: Math.round((win.height - height) * 0.5) - 18
        z: 2

        Rectangle {
            anchors.fill: parent
            radius: 24
            color: Qt.rgba(0.068, 0.082, 0.118, 0.92)
            border.width: 1
            border.color: Qt.rgba(0.965, 0.808, 0.569, 0.34)
        }

        ColumnLayout {
            id: glFallbackCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 22
            spacing: 12

            Text {
                text: "Graphics Unavailable"
                color: "#FFFBF2"
                font.pixelSize: 18
                font.weight: Font.DemiBold
                renderType: Text.NativeRendering
            }

            Text {
                Layout.fillWidth: true
                text: "Lull couldn't start your display graphics. Try updating your graphics drivers or restarting Lull."
                color: Qt.rgba(0.86, 0.88, 0.92, 0.86)
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                renderType: Text.NativeRendering
            }

            Text {
                Layout.fillWidth: true
                text: "Tip: You can still listen to Lull's ambient music in the background."
                color: Qt.rgba(0.965, 0.808, 0.569, 0.88)
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                renderType: Text.NativeRendering
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                GlassButton {
                    text: "Copy Support Info"
                    compact: true
                    accent: true
                    onClicked: studio.copyDiagnostics()
                }
                GlassButton {
                    text: "Close"
                    compact: true
                    subtle: true
                    onClicked: studio.quitApp()
                }
            }
        }
    }

    /* Root keyboard & visual scope (wraps all sheets so unhandled keys bubble cleanly) */
    Item {
        id: keyScope
        visible: !studioSoftwareFallback
        anchors.fill: parent
        focus: true
        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Escape) {
                win.handleEscape(event.isAutoRepeat)
                event.accepted = true
                return
            }

            /* Respect active TextInput (Search / Palette) for bare letter/symbol shortcuts */
            if (win.activeFocusItem && win.activeFocusItem.hasOwnProperty("cursorPosition")) {
                return
            }

            var noCmdMods = !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))
            if (noCmdMods && event.key === Qt.Key_Q) {
                if (!event.isAutoRepeat) studio.quitApp()
                event.accepted = true
                return
            }

            if (!noCmdMods) return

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

        /* =========================================================================
           1. Full-Bleed Cross-Platform QRhi Living Canvas (Vulkan / D3D12 / Metal / GL)
           ========================================================================= */
        LullCanvas {
            id: lullCanvas
            objectName: "lullCanvas"
            anchors.fill: parent
        }

        /* Crisp native vector Classic Clock Overlay on diegetic worlds (zero Cairo) */
        ClassicClockOverlay {
            id: classicClockOverlay
            sceneWidth: win.width
            sceneHeight: win.height
        }

        MouseArea {
            id: canvasMouse
            anchors.fill: parent
            cursorShape: win.shouldHideCursor ? Qt.BlankCursor : Qt.ArrowCursor
            acceptedButtons: Qt.LeftButton
            hoverEnabled: true
            property real lastWakeX: -999
            property real lastWakeY: -999

            onEntered: win.wakeDock()
            onPressed: function(mouse) {
                win.wakeDock()
                if (win.anySheetOpen) {
                    studio.closeSheets()
                    keyScope.forceActiveFocus()
                    return
                }
                if (Boolean(studio.settings.touch_canvas !== undefined ? studio.settings.touch_canvas : true)) {
                    lullCanvas.touchCanvas(mouse.x / Math.max(1, win.width), 1.0 - mouse.y / Math.max(1, win.height), 0.95, true)
                }
            }
            onPositionChanged: function(mouse) {
                if (Math.abs(mouse.x - lastWakeX) + Math.abs(mouse.y - lastWakeY) >= 1.5) {
                    lastWakeX = mouse.x
                    lastWakeY = mouse.y
                    if (studio.zenMode) {
                        if (mouse.y >= win.height - 68) {
                            zenHideGrace.stop()
                            win.zenEdgeHovered = true
                        } else if (win.zenEdgeHovered && !win.zenPillHovered) {
                            zenHideGrace.restart()
                        }
                    } else {
                        win.wakeDock()
                    }
                    if (win.width > 0 && win.height > 0) {
                        lullCanvas.setPointerNorm(mouse.x / win.width, 1.0 - mouse.y / win.height)
                    }
                }
                if (pressed && !win.anySheetOpen && Boolean(studio.settings.touch_canvas !== undefined ? studio.settings.touch_canvas : true)) {
                    lullCanvas.touchCanvas(mouse.x / Math.max(1, win.width), 1.0 - mouse.y / Math.max(1, win.height), 0.55, true)
                }
            }
            onReleased: function(mouse) {
                lullCanvas.touchCanvas(mouse.x / Math.max(1, win.width), 1.0 - mouse.y / Math.max(1, win.height), 0.0, false)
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
            x: ((studio.effectiveClockZone === "center" || studio.activeWorldId === "greenhouse") && !lookSheet.visible && !soundSheet.visible)
                ? 20
                : Math.round((win.width - width) * 0.5)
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
                    id: whisperStar
                    anchors.verticalCenter: parent.verticalCenter
                    buttonSize: 26
                    starred: studio.activeWorldFavorite
                    onHoveredChanged: {
                        if (hovered) {
                            win.requestTooltip(
                                whisperStar,
                                whisperBox,
                                studio.activeWorldFavorite ? "Remove Favorite" : "Favorite World",
                                "S",
                                "below"
                            )
                        } else {
                            win.clearTooltip(whisperStar)
                        }
                    }
                    onClicked: {
                        win.dismissTooltip()
                        studio.toggleFavorite(studio.activeWorldId)
                    }
                }
            }
        }

        /* =========================================================================
           4. Top-Right Status Pills (Update Available / Focus Timer / Snooze — ONLY when active!)
           ========================================================================= */
        Row {
            id: statusPills
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.topMargin: 18
            anchors.rightMargin: 18
            spacing: 8
            visible: (studio.focusActive || studio.focusCompleted) || (!studio.zenMode && (studio.updateAvailable || studio.updateBusy || studio.snoozeActive))

            GlassButton {
                id: btnUpdatePill
                visible: !studio.zenMode && (studio.updateAvailable || studio.updateBusy)
                text: studio.updatePillLabel
                compact: true
                accent: true
                onHoveredChanged: {
                    if (hovered) {
                        var tip = studio.updateBusy
                            ? String(studio.updateState.message || "Updating Lull…")
                            : "Open Updates in Settings"
                        win.requestTooltip(btnUpdatePill, statusPills, tip, "", "below")
                    } else {
                        win.clearTooltip(btnUpdatePill)
                    }
                }
                onClicked: {
                    win.dismissTooltip()
                    settingsSheet.activeTab = "tools"
                    studio.setActiveSheet("settings")
                }
            }

            /* Live Interactive Focus / Break Floating Glass Pill */
            Rectangle {
                id: focusHudPill
                visible: studio.focusActive || studio.focusCompleted
                implicitWidth: focusHudRow.implicitWidth + 20
                implicitHeight: 34
                radius: 17
                color: Qt.rgba(0.06, 0.075, 0.11, 0.78)
                border.width: 1
                border.color: studio.focusIsBreak
                    ? Qt.rgba(0.55, 0.88, 0.76, 0.45)
                    : Qt.rgba(0.965, 0.808, 0.569, 0.48)
                clip: true

                /* Subtle bottom progress bar */
                Rectangle {
                    visible: studio.focusActive
                    anchors.left: parent.left
                    anchors.bottom: parent.bottom
                    height: 2.5
                    width: Math.max(0, parent.width * Math.min(1.0, studio.focusProgress))
                    color: studio.focusIsBreak ? "#8CE0C3" : "#F6CE91"
                    Behavior on width { NumberAnimation { duration: 250; easing.type: Easing.OutCubic } }
                }

                RowLayout {
                    id: focusHudRow
                    anchors.centerIn: parent
                    spacing: 8

                    Rectangle {
                        implicitWidth: 7
                        implicitHeight: 7
                        radius: 3.5
                        color: studio.focusCompleted
                            ? "#8CE0C3"
                            : (studio.focusPaused ? "#9BA3B4" : (studio.focusIsBreak ? "#8CE0C3" : "#F6CE91"))
                    }

                    Text {
                        text: studio.focusCompleted
                            ? (studio.focusIsBreak ? "Break complete!" : "Focus complete!")
                            : (studio.focusTimeText + " · " + studio.focusPhaseLabel)
                        color: "#FFFBF2"
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        renderType: Text.NativeRendering
                    }

                    GlassButton {
                        visible: studio.focusActive
                        text: studio.focusPaused ? "Resume" : "Pause"
                        compact: true
                        buttonHeight: 22
                        fontSize: 11
                        horizontalPadding: 8
                        subtle: !studio.focusPaused
                        accent: studio.focusPaused
                        onClicked: studio.toggleFocusPause()
                    }

                    GlassButton {
                        visible: studio.focusActive
                        text: "×"
                        compact: true
                        buttonHeight: 22
                        fontSize: 12
                        horizontalPadding: 7
                        subtle: true
                        onClicked: studio.stopFocusTimer()
                    }

                    GlassButton {
                        visible: studio.focusCompleted && !studio.focusIsBreak
                        text: "5m Break"
                        compact: true
                        buttonHeight: 22
                        fontSize: 11
                        horizontalPadding: 9
                        accent: true
                        onClicked: studio.startFocusBreak(5)
                    }

                    GlassButton {
                        visible: studio.focusCompleted
                        text: "Done"
                        compact: true
                        buttonHeight: 22
                        fontSize: 11
                        horizontalPadding: 9
                        subtle: !studio.focusIsBreak
                        accent: studio.focusIsBreak
                        onClicked: studio.dismissFocusComplete()
                    }
                }
            }

            GlassButton {
                id: btnSnoozePill
                visible: !studio.zenMode && studio.snoozeActive
                text: studio.snoozeLabel
                compact: true
                accent: true
                onHoveredChanged: {
                    if (hovered) win.requestTooltip(btnSnoozePill, statusPills, "Resume Auto-Idle", "", "below")
                    else win.clearTooltip(btnSnoozePill)
                }
                onClicked: {
                    win.dismissTooltip()
                    studio.applySnooze("off")
                }
            }
        }

        /* =========================================================================
           5. Flagship Adaptive Now-Playing Surface (Live Artwork + Smart Placement)
           ========================================================================= */
        NowPlayingCard {
            id: nowPlayingCard
            blurSource: sharedBlurTex
            sharpSource: sharpSceneTex
            sceneWidth: win.width
            sceneHeight: win.height
            reducedTransparency: win.reducedTrans
            dockVisible: dockSpring.value > 0.05
            dockWidth: dockShell.fullW
            dockTopY: dockShell.y
            leftSheetOpen: lookSheet.visible || soundSheet.visible || focusSheet.visible
            rightSheetOpen: labSheet.visible
        }

        /* =========================================================================
           6. Calm Stationary Bottom Resting Handle (morphs seamlessly into dock!)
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
           7. Effortless Pure-Canvas / Zen Mode Bottom-Edge Recovery Pill
              (Zero chrome while viewing; move cursor to bottom edge to restore controls!)
           ========================================================================= */
        Item {
            id: zenRevealZone
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 68
            visible: studio.zenMode

            HoverHandler {
                onHoveredChanged: {
                    if (hovered) {
                        zenHideGrace.stop()
                        win.zenEdgeHovered = true
                    } else {
                        zenHideGrace.restart()
                    }
                }
            }
        }

        Item {
            id: zenRecoveryPill
            readonly property real t: Math.max(0.0, Math.min(1.0, zenRecoverySpring.value))
            width: zenRecRow.implicitWidth + 28
            height: 42
            x: Math.round((win.width - width) * 0.5)
            y: Math.round(win.height - height - 20 + (1.0 - t) * 26)
            opacity: Math.max(0.0, Math.min(1.0, t * 1.35))
            visible: zenRecoverySpring.value > 0.01

            SpringValue {
                id: zenPillScale
                target: zenPillMa.pressed ? 0.965 : (zenPillMa.containsMouse ? 1.018 : 1.0)
                stiffness: 680
                dampingRatio: 0.78
            }

            scale: zenPillScale.value

            LiquidGlass {
                anchors.fill: parent
                blurSource: sharedBlurTex
                sharpSource: sharpSceneTex
                sceneWidth: win.width
                sceneHeight: win.height
                originX: zenRecoveryPill.x
                originY: zenRecoveryPill.y
                glassRadius: 21
                shadowPad: 38
                tintColor: Qt.rgba(0.058, 0.072, 0.104, 0.76)
                borderColor: Qt.rgba(0.965, 0.808, 0.569, zenPillMa.containsMouse ? 0.58 : 0.36)
                refractStrength: 3.8
                shadowStrength: 0.82
                reducedTransparency: win.reducedTrans
            }

            Row {
                id: zenRecRow
                anchors.centerIn: parent
                spacing: 9

                DockIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "restore_ui"
                    iconSize: 16
                    iconColor: "#F6CE91"
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Show Controls"
                    color: "#FFFBF2"
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    renderType: Text.NativeRendering
                }

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    implicitWidth: zenKeyLbl.implicitWidth + 11
                    implicitHeight: 20
                    radius: 6
                    color: Qt.rgba(0.965, 0.808, 0.569, 0.16)
                    border.width: 1
                    border.color: Qt.rgba(0.965, 0.808, 0.569, 0.38)
                    Text {
                        id: zenKeyLbl
                        anchors.centerIn: parent
                        text: "H"
                        color: "#F6CE91"
                        font.family: "JetBrains Mono, monospace"
                        font.pixelSize: 10
                        font.weight: Font.Bold
                        renderType: Text.NativeRendering
                    }
                }
            }

            MouseArea {
                id: zenPillMa
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onEntered: {
                    zenHideGrace.stop()
                    win.zenPillHovered = true
                }
                onExited: {
                    win.zenPillHovered = false
                    zenHideGrace.restart()
                }
                onClicked: {
                    win.zenEdgeHovered = false
                    win.zenPillHovered = false
                    studio.setZenMode(false)
                    win.wakeDock()
                }
            }
        }

        /* =========================================================================
           8. Auto-Hiding Morphing Liquid Glass Floating Dock
              (4 Calm Verbs: Worlds · Sound · Look · Settings + Search · Fullscreen · Shortcuts)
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
                    else idleHideTimer.restart()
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
                        tooltipText: "Browse Worlds"
                        tooltipShortcut: "G"
                        active: studio.activeSheet === "worlds"
                        onHoveredChanged: {
                            if (hovered) win.requestTooltip(btnWorlds, dockShell, tooltipText, tooltipShortcut, "above")
                            else win.clearTooltip(btnWorlds)
                        }
                        onClicked: {
                            win.dismissTooltip()
                            studio.toggleSheet("worlds")
                        }
                    }
                    GlassButton {
                        id: btnSound
                        text: "Sound"
                        tooltipText: "Soundscape Mixer"
                        tooltipShortcut: "A"
                        active: studio.activeSheet === "sound"
                        onHoveredChanged: {
                            if (hovered) win.requestTooltip(btnSound, dockShell, tooltipText, tooltipShortcut, "above")
                            else win.clearTooltip(btnSound)
                        }
                        onClicked: {
                            win.dismissTooltip()
                            studio.toggleSheet("sound")
                        }
                    }
                    GlassButton {
                        id: btnLook
                        text: "Look"
                        tooltipText: "Look & Clocks"
                        tooltipShortcut: "C"
                        active: studio.activeSheet === "look"
                        onHoveredChanged: {
                            if (hovered) win.requestTooltip(btnLook, dockShell, tooltipText, tooltipShortcut, "above")
                            else win.clearTooltip(btnLook)
                        }
                        onClicked: {
                            win.dismissTooltip()
                            studio.toggleSheet("look")
                        }
                    }
                    GlassButton {
                        id: btnFocus
                        text: studio.focusActive ? ("Focus · " + studio.focusTimeText) : "Focus"
                        tooltipText: "Focus Timer (Pomodoro)"
                        tooltipShortcut: ""
                        active: studio.activeSheet === "focus" || studio.focusActive
                        onHoveredChanged: {
                            if (hovered) win.requestTooltip(btnFocus, dockShell, tooltipText, tooltipShortcut, "above")
                            else win.clearTooltip(btnFocus)
                        }
                        onClicked: {
                            win.dismissTooltip()
                            studio.toggleSheet("focus")
                        }
                    }
                    GlassButton {
                        id: btnSettings
                        text: "Settings"
                        tooltipText: "Settings"
                        tooltipShortcut: "Ctrl+,"
                        active: studio.activeSheet === "settings"
                        onHoveredChanged: {
                            if (hovered) win.requestTooltip(btnSettings, dockShell, tooltipText, tooltipShortcut, "above")
                            else win.clearTooltip(btnSettings)
                        }
                        onClicked: {
                            win.dismissTooltip()
                            studio.toggleSheet("settings")
                        }
                    }

                    Rectangle {
                        width: 1
                        height: 22
                        anchors.verticalCenter: parent.verticalCenter
                        color: Qt.rgba(1.0, 0.97, 0.91, 0.16)
                    }

                    GlassButton {
                        id: btnSearch
                        iconName: "search"
                        iconSize: 17
                        tooltipText: "Quick Jump & Search"
                        tooltipShortcut: "/"
                        active: studio.activeSheet === "palette"
                        onHoveredChanged: {
                            if (hovered) win.requestTooltip(btnSearch, dockShell, tooltipText, tooltipShortcut, "above")
                            else win.clearTooltip(btnSearch)
                        }
                        onClicked: {
                            win.dismissTooltip()
                            studio.toggleSheet("palette")
                        }
                    }
                    GlassButton {
                        id: btnFullscreen
                        iconName: studio.fullscreen ? "fullscreen_exit" : "fullscreen"
                        iconSize: 17
                        tooltipText: studio.fullscreen ? "Exit Fullscreen" : "Enter Fullscreen"
                        tooltipShortcut: "F"
                        active: studio.fullscreen
                        onHoveredChanged: {
                            if (hovered) win.requestTooltip(btnFullscreen, dockShell, tooltipText, tooltipShortcut, "above")
                            else win.clearTooltip(btnFullscreen)
                        }
                        onClicked: {
                            win.dismissTooltip()
                            studio.toggleFullscreen()
                        }
                    }
                    GlassButton {
                        id: btnShortcuts
                        iconName: "shortcuts"
                        iconSize: 17
                        tooltipText: "Keyboard Shortcuts"
                        tooltipShortcut: "?"
                        active: studio.activeSheet === "shortcuts"
                        onHoveredChanged: {
                            if (hovered) win.requestTooltip(btnShortcuts, dockShell, tooltipText, tooltipShortcut, "above")
                            else win.clearTooltip(btnShortcuts)
                        }
                        onClicked: {
                            win.dismissTooltip()
                            studio.toggleSheet("shortcuts")
                        }
                    }
                }
            }
        }

        /* Floating Liquid Glass Hover Tooltip (glides smoothly across dock & chrome controls) */
        GlassTooltip {
            id: dockTooltip
            blurSource: sharedBlurTex
            sharpSource: sharpSceneTex
            sceneWidth: win.width
            sceneHeight: win.height
            reducedTransparency: win.reducedTrans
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

        FocusSheet {
            id: focusSheet
            blurSource: sharedBlurTex
            sharpSource: sharpSceneTex
            sceneWidth: win.width
            sceneHeight: win.height
            isOpen: studio.activeSheet === "focus"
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

        TourSheet {
            id: tourSheet
            blurSource: sharedBlurTex
            sharpSource: sharpSceneTex
            sceneWidth: win.width
            sceneHeight: win.height
            isOpen: studio.activeSheet === "tour"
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
            readonly property bool placeLeft: studio.effectiveClockZone === "top_right"
            width: Math.min(390, win.width - 40)
            height: 162
            x: placeLeft
                ? (20 - (1.0 - metricsSpring.value) * 28)
                : (win.width - width - 20 + (1.0 - metricsSpring.value) * 28)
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
                    text: "LULL STUDIO · QT 6 QUICK · " + studio.displayRefreshHz + " HZ"
                    color: "#F6CE91"; font.pixelSize: 11; font.weight: Font.Bold; font.letterSpacing: 1.0; renderType: Text.NativeRendering
                }
                Text {
                    text: "GL: " + String((studio.engineStatus || ({})).gl_version || "initializing…")
                    color: "#FFFBF2"; font.family: "JetBrains Mono, monospace"; font.pixelSize: 12; elide: Text.ElideRight; width: parent.width; renderType: Text.NativeRendering
                }
                Text {
                    text: "GPU: " + studio.gpuTier + " · scale " + Math.round(studio.dynamicScale * 100) + "%" + (studio.hasCompute ? " · compute" : " · frag-only")
                    color: "#D5D7DF"; font.family: "JetBrains Mono, monospace"; font.pixelSize: 12; elide: Text.ElideRight; width: parent.width; renderType: Text.NativeRendering
                }
                Text {
                    text: "UI Present: " + springClock.presentFps.toFixed(1) + " Hz  (p50 " + springClock.p50Ms.toFixed(2) + " / p95 " + springClock.p95Ms.toFixed(2) + " ms)"
                    color: "#FFFBF2"; font.family: "JetBrains Mono, monospace"; font.pixelSize: 12; renderType: Text.NativeRendering
                }
                Text {
                    text: "World (" + String(studio.settings.pacing || "whisper") + "): " + lullCanvas.worldFps.toFixed(1) + " fps · GPU " + Number((studio.engineStatus || ({})).gpu_ms || 0).toFixed(2) + " ms"
                    color: "#D5D7DF"; font.family: "JetBrains Mono, monospace"; font.pixelSize: 12; renderType: Text.NativeRendering
                }
                Text {
                    text: "Analytic Springs: " + springClock.springStepsPerSec.toFixed(1) + " steps/s  (active: " + springClock.activeSprings + ")"
                    color: "#D5D7DF"; font.family: "JetBrains Mono, monospace"; font.pixelSize: 12; renderType: Text.NativeRendering
                }
            }
        }
    }
}
