import QtQuick
import QtQuick.Layouts
import LullStudio 1.0

/* Flagship Now-Playing Surface:
   - Calm ambient capsule at rest: crisp rounded live album art, title/artist,
     whisper 3-bar living pulse, and a 2 px luminous progress hair-track.
   - Smooth 144 Hz spring expansion on pointer intent: reveals live timestamp,
     clickable scrub bar, player identity, and tactile Previous / Play-Pause / Next.
   - Dual-palette adaptive Liquid Glass harmonizes seamlessly over both dark
     worlds (warm obsidian glass) and bright worlds like Sumi / Counterform
     (frosted parchment glass with deep charcoal ink).
   - Smart non-colliding placement dodges bottom-left overlay clocks, open sheets,
     and the floating dock on compact windows. */
Item {
    id: root

    required property var blurSource
    required property var sharpSource
    required property real sceneWidth
    required property real sceneHeight
    property bool reducedTransparency: false
    property bool dockVisible: false
    property real dockWidth: 460
    property real dockTopY: sceneHeight - 76
    property bool leftSheetOpen: false
    property bool rightSheetOpen: false

    property bool hovered: false
    property bool intentActive: false
    property bool lightSurface: false

    readonly property bool clockAtBottomLeft: {
        var showClk = Boolean(studio.settings.show_clock !== undefined ? studio.settings.show_clock : true)
        if (!showClk) return false
        var pos = String(studio.settings.clock_pos || "auto")
        if (pos === "bottom_left") return true
        if (pos !== "auto") return false
        return !studio.activeWorldIsDiegetic && studio.effectiveClockZone === "bottom_left"
    }

    readonly property bool preferRight: {
        if (clockAtBottomLeft) return true
        if (leftSheetOpen && !rightSheetOpen) return true
        return false
    }

    readonly property real localLuma: preferRight ? studio.sceneLumaBottomRight : studio.sceneLumaBottomLeft

    onLocalLumaChanged: {
        if (lightSurface) {
            if (localLuma < 0.42) lightSurface = false
        } else {
            if (localLuma > 0.54) lightSurface = true
        }
    }
    Component.onCompleted: {
        lightSurface = localLuma > 0.50
        lightSpring.snapTo(lightSurface ? 1.0 : 0.0)
        sideSpring.snapTo(preferRight ? 1.0 : 0.0)
        bottomYSpring.snapTo(targetBottomY)
        syncArtSource()
    }

    onSceneHeightChanged: bottomYSpring.snapTo(targetBottomY)

    /* Two-slot artwork crossfade so track changes never flash empty */
    property string artUrlA: ""
    property string artUrlB: ""
    property bool showingA: true

    function syncArtSource() {
        var u = studio.mediaArtUrl
        if (!u || u.length === 0) {
            artUrlA = ""
            artUrlB = ""
            return
        }
        if (showingA) {
            if (artUrlA === u) return
            artUrlB = u
            showingA = false
        } else {
            if (artUrlB === u) return
            artUrlA = u
            showingA = true
        }
    }

    Connections {
        target: studio
        function onMediaChanged() { root.syncArtSource() }
    }

    function formatTime(sec) {
        var s = Math.max(0, Math.floor(sec || 0))
        var m = Math.floor(s / 60)
        var rem = s % 60
        return m + ":" + (rem < 10 ? "0" : "") + rem
    }

    function lerpColor(a, b, t) {
        return Qt.rgba(
            a.r + (b.r - a.r) * t,
            a.g + (b.g - a.g) * t,
            a.b + (b.b - a.b) * t,
            a.a + (b.a - a.a) * t
        )
    }

    /* 144 Hz Analytical Springs */
    SpringValue {
        id: visSpring
        target: studio.mediaVisible ? 1.0 : 0.0
        stiffness: 340
        dampingRatio: 0.90
    }

    SpringValue {
        id: expandSpring
        target: root.intentActive ? 1.0 : 0.0
        stiffness: 380
        dampingRatio: 0.88
    }

    SpringValue {
        id: lightSpring
        target: root.lightSurface ? 1.0 : 0.0
        stiffness: 240
        dampingRatio: 0.95
    }

    readonly property real visT: Math.max(0.0, Math.min(1.0, visSpring.value))
    readonly property real expT: Math.max(0.0, Math.min(1.0, expandSpring.value))
    readonly property real ltT: Math.max(0.0, Math.min(1.0, lightSpring.value))

    readonly property real restWidth: Math.min(286, Math.max(228, Math.max(titleMetrics.advanceWidth, artistMetrics.advanceWidth) + 104))
    readonly property real openWidth: Math.min(318, Math.max(284, sceneWidth - 40))
    readonly property real cardW: Math.min(sceneWidth - 36, restWidth + (openWidth - restWidth) * expT)
    readonly property real cardH: 60 + 46 * expT

    readonly property real dockLeftEdge: (sceneWidth - dockWidth) * 0.5
    readonly property real dockRightEdge: (sceneWidth + dockWidth) * 0.5
    readonly property bool needsDockLift: dockVisible && (
        preferRight
            ? ((sceneWidth - cardW - 20) < (dockRightEdge + 16))
            : ((20 + cardW) > (dockLeftEdge - 16))
    )
    readonly property real targetBottomY: needsDockLift
        ? Math.max(76 + cardH, dockTopY - 14)
        : (sceneHeight - 22)

    SpringValue {
        id: sideSpring
        target: root.preferRight ? 1.0 : 0.0
        stiffness: 320
        dampingRatio: 0.90
    }

    SpringValue {
        id: bottomYSpring
        target: root.targetBottomY
        stiffness: 360
        dampingRatio: 0.90
    }

    readonly property real slideOffset: (1.0 - visT) * (preferRight ? 24 : -24)
    readonly property real leftX: 20
    readonly property real rightX: Math.max(20, sceneWidth - cardW - 20)

    width: Math.round(cardW)
    height: Math.round(cardH)
    x: Math.round(leftX + (rightX - leftX) * sideSpring.value + slideOffset)
    y: Math.round(bottomYSpring.value - cardH)
    opacity: visT
    visible: visT > 0.01

    /* Harmonized Adaptive Palette (Dark Obsidian <-> Bright Frosted Parchment) */
    readonly property color accentTone: studio.mediaHasArt ? studio.mediaAccent : Qt.rgba(0.965, 0.808, 0.569, 1.0)
    readonly property color darkAccent: Qt.rgba(
        Math.min(1.0, accentTone.r * 0.65 + 0.35),
        Math.min(1.0, accentTone.g * 0.65 + 0.30),
        Math.min(1.0, accentTone.b * 0.65 + 0.22),
        1.0
    )
    readonly property color brightAccent: Qt.rgba(
        accentTone.r * 0.56 + 0.08,
        accentTone.g * 0.48 + 0.06,
        accentTone.b * 0.44 + 0.05,
        1.0
    )
    readonly property color uiAccent: lerpColor(darkAccent, brightAccent, ltT)
    readonly property color primaryInk: lerpColor(Qt.rgba(1.0, 0.984, 0.949, 0.98), Qt.rgba(0.082, 0.094, 0.130, 0.96), ltT)
    readonly property color secondaryInk: lerpColor(Qt.rgba(0.84, 0.86, 0.90, 0.78), Qt.rgba(0.18, 0.21, 0.27, 0.76), ltT)
    readonly property color tertiaryInk: lerpColor(Qt.rgba(0.84, 0.86, 0.90, 0.55), Qt.rgba(0.20, 0.23, 0.30, 0.58), ltT)
    readonly property color glassTint: lerpColor(Qt.rgba(0.055, 0.068, 0.098, 0.62), Qt.rgba(0.955, 0.940, 0.912, 0.78), ltT)
    readonly property color glassRim: lerpColor(Qt.rgba(1.0, 0.97, 0.91, 0.22 + 0.10 * expT), Qt.rgba(0.10, 0.12, 0.16, 0.16 + 0.08 * expT), ltT)
    readonly property color trackBg: lerpColor(Qt.rgba(1.0, 0.98, 0.94, 0.14), Qt.rgba(0.08, 0.10, 0.14, 0.14), ltT)
    readonly property color ctrlHoverBg: lerpColor(Qt.rgba(1.0, 0.98, 0.94, 0.14), Qt.rgba(0.08, 0.10, 0.14, 0.10), ltT)

    TextMetrics {
        id: titleMetrics
        font.pixelSize: 13
        font.weight: Font.DemiBold
        text: studio.mediaTitle
    }
    TextMetrics {
        id: artistMetrics
        font.pixelSize: 11
        font.weight: Font.Medium
        text: studio.mediaArtist.length > 0 ? studio.mediaArtist : studio.mediaPlayerName
    }

    Timer {
        id: collapseGrace
        interval: 380
        repeat: false
        onTriggered: {
            if (!root.hovered) root.intentActive = false
        }
    }

    LiquidGlass {
        anchors.fill: parent
        blurSource: root.blurSource
        sharpSource: root.sharpSource
        sceneWidth: root.sceneWidth
        sceneHeight: root.sceneHeight
        originX: root.x
        originY: root.y
        glassRadius: 18 + 2 * root.expT
        shadowPad: 40
        tintColor: root.glassTint
        borderColor: root.glassRim
        refractStrength: 3.8
        shadowStrength: 0.76 - 0.34 * root.ltT
        reducedTransparency: root.reducedTransparency
    }

    /* Subtle artwork-colored ambient glow inside the left edge (restrained, zero mud) */
    Rectangle {
        x: 6
        y: 6
        width: 56
        height: 56
        radius: 28
        visible: studio.mediaHasArt && !root.reducedTransparency
        opacity: (0.16 + 0.08 * root.expT) * (1.0 - 0.45 * root.ltT)
        color: root.accentTone
    }

    HoverHandler {
        id: cardHover
        onHoveredChanged: {
            root.hovered = hovered
            if (hovered) {
                collapseGrace.stop()
                root.intentActive = true
            } else {
                collapseGrace.restart()
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        onClicked: function(mouse) {
            mouse.accepted = true
            if (!root.intentActive) root.intentActive = true
        }
    }

    /* ========= TOP ROW: CRISP ARTWORK + TRACK INFO + WHISPER PULSE ========= */
    Item {
        id: topRow
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: 10
        anchors.rightMargin: 12
        anchors.topMargin: 8
        height: 44

        /* Rounded-square live artwork with anti-aliased SDF clipping */
        Item {
            id: artFrame
            width: 44
            height: 44
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter

            Rectangle {
                anchors.fill: parent
                radius: 10
                color: root.lerpColor(Qt.rgba(0.11, 0.13, 0.18, 0.90), Qt.rgba(0.86, 0.84, 0.80, 0.92), root.ltT)
                border.width: 1
                border.color: root.lerpColor(Qt.rgba(1.0, 0.98, 0.94, 0.14), Qt.rgba(0.10, 0.12, 0.16, 0.14), root.ltT)

                DockIcon {
                    anchors.centerIn: parent
                    visible: !studio.mediaHasArt
                    iconName: "music_note"
                    iconSize: 18
                    iconColor: root.uiAccent
                    opacity: 0.85
                }
            }

            Item {
                anchors.fill: parent
                visible: studio.mediaHasArt
                layer.enabled: true
                layer.smooth: true
                layer.effect: ShaderEffect {
                    property size u_Size: Qt.size(artFrame.width, artFrame.height)
                    property real u_Radius: 10.0
                    fragmentShader: shaderDirUrl + "/rounded_card.frag.qsb"
                }

                Image {
                    anchors.fill: parent
                    source: root.artUrlA
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    cache: false
                    smooth: true
                    mipmap: true
                    opacity: root.showingA && status === Image.Ready ? 1.0 : 0.0
                    Behavior on opacity { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
                }

                Image {
                    anchors.fill: parent
                    source: root.artUrlB
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    cache: false
                    smooth: true
                    mipmap: true
                    opacity: !root.showingA && status === Image.Ready ? 1.0 : 0.0
                    Behavior on opacity { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
                }
            }

            /* Crisp specular inner rim over artwork */
            Rectangle {
                anchors.fill: parent
                radius: 10
                color: "transparent"
                border.width: 1
                border.color: root.lerpColor(Qt.rgba(1.0, 0.98, 0.94, 0.18), Qt.rgba(0.10, 0.12, 0.16, 0.16), root.ltT)
            }
        }

        /* Track Title + Artist */
        Column {
            anchors.left: artFrame.right
            anchors.leftMargin: 11
            anchors.right: pulseRow.left
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2

            Text {
                width: parent.width
                text: studio.mediaTitle
                color: root.primaryInk
                font.pixelSize: 13
                font.weight: Font.DemiBold
                elide: Text.ElideRight
                renderType: Text.NativeRendering
            }

            Text {
                width: parent.width
                text: studio.mediaArtist.length > 0 ? studio.mediaArtist : studio.mediaPlayerName
                color: root.secondaryInk
                font.pixelSize: 11
                font.weight: Font.Medium
                elide: Text.ElideRight
                visible: text.length > 0
                renderType: Text.NativeRendering
            }
        }

        /* Whisper 3-bar living pulse (at rest shows playback life without loud buttons) */
        Row {
            id: pulseRow
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2.5
            height: 14

            Repeater {
                model: 3
                delegate: Rectangle {
                    required property int index
                    width: 2.2
                    radius: 1.1
                    anchors.bottom: parent.bottom
                    color: studio.mediaPlaying ? root.uiAccent : root.tertiaryInk
                    height: studio.mediaPlaying ? barH : 3.5

                    property real barH: 5 + index * 2.5

                    SequentialAnimation on barH {
                        running: root.visible && studio.mediaPlaying
                        loops: Animation.Infinite
                        NumberAnimation {
                            to: index === 1 ? 13.0 : (index === 0 ? 10.5 : 11.5)
                            duration: 380 + index * 110
                            easing.type: Easing.InOutSine
                        }
                        NumberAnimation {
                            to: 3.5 + (index % 2) * 1.5
                            duration: 420 + (2 - index) * 95
                            easing.type: Easing.InOutSine
                        }
                    }
                }
            }
        }
    }

    /* ========= AT-REST PROGRESS HAIR-TRACK (fades smoothly into scrub bar on intent) ========= */
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        anchors.bottomMargin: 4
        height: 2
        radius: 1
        color: root.trackBg
        opacity: (studio.mediaHasDuration || studio.mediaProgress > 0.002) ? Math.max(0.0, 1.0 - root.expT * 1.6) : 0.0
        visible: opacity > 0.01

        Rectangle {
            width: Math.max(0, Math.min(parent.width, parent.width * studio.mediaProgress))
            height: parent.height
            radius: 1
            color: root.uiAccent
        }
    }

    /* ========= ON-INTENT EXPANDED SHELF: SCRUB BAR + SOURCE + TRANSPORT ========= */
    Item {
        id: intentShelf
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        anchors.bottomMargin: 8
        height: 44
        opacity: Math.max(0.0, Math.min(1.0, (root.expT - 0.18) / 0.82))
        visible: opacity > 0.01

        /* Interactive scrub bar + crisp elapsed / duration timestamps */
        RowLayout {
            id: progressRow
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            spacing: 7
            visible: studio.mediaHasDuration

            Text {
                text: root.formatTime(studio.mediaPositionSec)
                color: root.tertiaryInk
                font.family: "JetBrains Mono"
                font.pixelSize: 10
                renderType: Text.NativeRendering
            }

            Item {
                id: scrubArea
                Layout.fillWidth: true
                height: 12

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width
                    height: scrubMa.containsMouse && studio.mediaCanSeek ? 4 : 2.5
                    radius: height * 0.5
                    color: root.trackBg

                    Rectangle {
                        width: Math.max(0, Math.min(parent.width, parent.width * studio.mediaProgress))
                        height: parent.height
                        radius: parent.radius
                        color: root.uiAccent
                    }
                }

                MouseArea {
                    id: scrubMa
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: studio.mediaCanSeek && studio.mediaHasDuration
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: function(mouse) {
                        var frac = Math.max(0.0, Math.min(1.0, mouse.x / Math.max(1.0, width)))
                        studio.mediaSeekFraction(frac)
                    }
                }
            }

            Text {
                text: root.formatTime(studio.mediaDurationSec)
                color: root.tertiaryInk
                font.family: "JetBrains Mono"
                font.pixelSize: 10
                renderType: Text.NativeRendering
            }
        }

        /* Bottom row: Player source identity + clean tactile transport controls */
        RowLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 28
            spacing: 6

            Text {
                Layout.fillWidth: true
                text: studio.mediaAlbum.length > 0
                    ? (studio.mediaPlayerName + " · " + studio.mediaAlbum)
                    : studio.mediaPlayerName
                color: root.tertiaryInk
                font.pixelSize: 11
                font.weight: Font.Medium
                elide: Text.ElideRight
                renderType: Text.NativeRendering
            }

            /* Previous Track */
            Item {
                width: 26
                height: 26
                opacity: studio.mediaCanGoPrevious ? 1.0 : 0.34

                SpringValue {
                    id: prevScale
                    target: prevMa.pressed ? 0.88 : (prevMa.containsMouse ? 1.08 : 1.0)
                    stiffness: 680
                    dampingRatio: 0.78
                }

                Rectangle {
                    anchors.fill: parent
                    radius: 13
                    scale: prevScale.value
                    color: prevMa.containsMouse && studio.mediaCanGoPrevious ? root.ctrlHoverBg : "transparent"

                    DockIcon {
                        anchors.centerIn: parent
                        iconName: "media_prev"
                        iconSize: 13
                        iconColor: root.primaryInk
                    }
                }

                MouseArea {
                    id: prevMa
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: studio.mediaCanGoPrevious
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: studio.mediaPrevious()
                }
            }

            /* Primary Play / Pause */
            Item {
                width: 30
                height: 30
                opacity: studio.mediaCanPlayPause ? 1.0 : 0.40

                SpringValue {
                    id: playScale
                    target: playMa.pressed ? 0.90 : (playMa.containsMouse ? 1.06 : 1.0)
                    stiffness: 680
                    dampingRatio: 0.78
                }

                Rectangle {
                    anchors.fill: parent
                    radius: 15
                    scale: playScale.value
                    color: root.lerpColor(
                        Qt.rgba(root.uiAccent.r, root.uiAccent.g, root.uiAccent.b, playMa.containsMouse ? 0.30 : 0.20),
                        Qt.rgba(root.uiAccent.r, root.uiAccent.g, root.uiAccent.b, playMa.containsMouse ? 0.24 : 0.15),
                        root.ltT
                    )
                    border.width: 1
                    border.color: Qt.rgba(root.uiAccent.r, root.uiAccent.g, root.uiAccent.b, playMa.containsMouse ? 0.62 : 0.40)

                    DockIcon {
                        anchors.centerIn: parent
                        iconName: studio.mediaPlaying ? "media_pause" : "media_play"
                        iconSize: 14
                        iconColor: root.primaryInk
                    }
                }

                MouseArea {
                    id: playMa
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: studio.mediaCanPlayPause
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: studio.mediaPlayPause()
                }
            }

            /* Next Track */
            Item {
                width: 26
                height: 26
                opacity: studio.mediaCanGoNext ? 1.0 : 0.34

                SpringValue {
                    id: nextScale
                    target: nextMa.pressed ? 0.88 : (nextMa.containsMouse ? 1.08 : 1.0)
                    stiffness: 680
                    dampingRatio: 0.78
                }

                Rectangle {
                    anchors.fill: parent
                    radius: 13
                    scale: nextScale.value
                    color: nextMa.containsMouse && studio.mediaCanGoNext ? root.ctrlHoverBg : "transparent"

                    DockIcon {
                        anchors.centerIn: parent
                        iconName: "media_next"
                        iconSize: 13
                        iconColor: root.primaryInk
                    }
                }

                MouseArea {
                    id: nextMa
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: studio.mediaCanGoNext
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: studio.mediaNext()
                }
            }
        }
    }
}
