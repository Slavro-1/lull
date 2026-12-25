import QtQuick
import QtQuick.Layouts

/* Crisp native vector Classic Clock Overlay for the 6 diegetic worlds when the user
   explicitly selects Clock Mode = "classic" (zero Cairo dependency, full HiDPI & cross-platform).
   Implements all 5 canonical styles (Editorial, Modern, Orbital, Tategaki/Seal, Minimal),
   4 placement zones + auto, per-world signature accents, subtle OLED burn-in drift,
   and real-time adaptive dark/light ink driven by RHI 5-zone async luminance sampling. */
Item {
    id: root

    required property real sceneWidth
    required property real sceneHeight

    readonly property bool shouldShow: !studio.zenMode && studio.clockMode === "classic" && studio.activeWorldIsDiegetic
    visible: shouldShow
    opacity: shouldShow ? (subtle ? 0.62 : 0.94) : 0.0
    Behavior on opacity { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }

    anchors.fill: parent
    z: 4

    readonly property string rawStyle: String(studio.settings.clock_style || "auto")
    readonly property string rawPos: String(studio.settings.clock_pos || "auto")
    readonly property bool use24h: Boolean(studio.settings.clock_24h)
    readonly property bool subtle: Boolean(studio.settings.clock_subtle)
    readonly property string worldId: String(studio.activeWorldId || "rainroom")

    readonly property string resolvedZone: {
        var z = String(studio.effectiveClockZone || "top_left")
        if (z === "top_right" || z === "center" || z === "bottom_left" || z === "top_left") return z
        return "top_left"
    }

    readonly property var worldAutoSpec: {
        if (worldId === "hifi")        return { style: "modern",    accent: Qt.rgba(1.00, 0.66, 0.28, 1.0) }
        if (worldId === "observatory") return { style: "orbital",   accent: Qt.rgba(0.95, 0.78, 0.42, 1.0) }
        if (worldId === "alcove")      return { style: "seal",      accent: Qt.rgba(0.96, 0.74, 0.44, 1.0) }
        if (worldId === "cistern")     return { style: "editorial", accent: Qt.rgba(0.94, 0.62, 0.40, 1.0) }
        if (worldId === "greenhouse")  return { style: "editorial", accent: Qt.rgba(0.82, 0.90, 0.66, 1.0) }
        return { style: "editorial", accent: Qt.rgba(0.98, 0.76, 0.44, 1.0) } // rainroom default
    }

    readonly property string resolvedStyle: {
        var s = rawStyle
        if (s === "auto" || s === "signature" || s === "") return worldAutoSpec.style
        if (s === "split_tile" || s === "nixie" || s === "swiss" || s === "chrono" || s === "split" || s === "mono") return "modern"
        if (s === "ghost" || s === "horizon") return "minimal"
        if (s === "aperture") return "orbital"
        if (s === "monument") return "editorial"
        return s
    }

    readonly property real zoneLuma: {
        if (resolvedZone === "top_right") return Number(studio.sceneLumaTopRight || 0.15)
        if (resolvedZone === "center") return Number(studio.sceneLumaTopCenter || 0.15)
        if (resolvedZone === "bottom_left") return Number(studio.sceneLumaBottomLeft || 0.15)
        return Number(studio.sceneLumaTopLeft || 0.15)
    }
    readonly property bool lightBg: zoneLuma > 0.54

    readonly property color inkColor: lightBg
        ? Qt.rgba(0.082, 0.092, 0.125, 0.98)
        : Qt.rgba(0.995, 0.986, 0.962, 0.99)
    readonly property color secondaryInk: lightBg
        ? Qt.rgba(0.11, 0.12, 0.16, 0.80)
        : Qt.rgba(0.96, 0.95, 0.92, 0.82)
    readonly property color shadowColor: lightBg
        ? Qt.rgba(1.0, 0.98, 0.94, 0.34)
        : Qt.rgba(0.0, 0.0, 0.0, 0.34)
    readonly property color baseAccent: (rawStyle === "auto" || rawStyle === "")
        ? worldAutoSpec.accent
        : Qt.rgba(0.985, 0.842, 0.640, 1.0)
    readonly property color accentColor: lightBg
        ? Qt.rgba(baseAccent.r * 0.62, baseAccent.g * 0.52, baseAccent.b * 0.48, 1.0)
        : baseAccent

    readonly property real s: Math.max((sceneWidth < 960 || sceneHeight < 560) ? 0.68 : 0.85,
                                       Math.min(1.45, Math.min(Math.sqrt(sceneWidth / 1920.0), Math.sqrt(sceneHeight / 1080.0))))
    readonly property real ds: Math.max(0.78, Math.min(sceneWidth / 1440.0, sceneHeight / 810.0))
    readonly property real safeMargin: Math.max(28 * s, 0.032 * Math.min(sceneWidth, sceneHeight))
    readonly property real mx: Math.max(safeMargin, 0.042 * sceneWidth)
    readonly property real my: Math.max(safeMargin, 0.044 * sceneHeight)

    // Live clock values refreshed every 200ms (smooth orbital second sweep without excessive CPU load)
    property date now: new Date()
    property real driftX: 0
    property real driftY: 0

    Timer {
        interval: root.resolvedStyle === "orbital" ? 120 : 500
        running: root.shouldShow
        repeat: true
        triggeredOnStart: true
        onTriggered: {
            var d = new Date()
            root.now = d
            var t = d.getTime() * 0.000018
            root.driftX = Math.sin(t) * 3.8
            root.driftY = Math.cos(t * 0.73) * 3.2
            if (orbitalCanvas.visible) orbitalCanvas.requestPaint()
        }
    }

    readonly property int hour24: now.getHours()
    readonly property int hour12: (hour24 % 12) === 0 ? 12 : (hour24 % 12)
    readonly property string hourStr: use24h
        ? (hour24 < 10 ? "0" + hour24 : "" + hour24)
        : ("" + hour12)
    readonly property string hourPadded: {
        var h = use24h ? hour24 : hour12
        return h < 10 ? "0" + h : "" + h
    }
    readonly property string minStr: {
        var m = now.getMinutes()
        return m < 10 ? "0" + m : "" + m
    }
    readonly property string ampmStr: hour24 >= 12 ? "PM" : "AM"
    readonly property real secFrac: (now.getSeconds() + now.getMilliseconds() / 1000.0) / 60.0
    readonly property string longDateStr: Qt.formatDate(now, "dddd, MMMM d")
    readonly property string shortDateStr: Qt.formatDate(now, "ddd, MMM d")
    readonly property string orbitalDateStr: use24h
        ? Qt.formatDate(now, "ddd d").toUpperCase()
        : (Qt.formatDate(now, "ddd d").toUpperCase() + " · " + ampmStr)

    // Positioned container with subtle radial readability scrim
    Item {
        id: clockAnchor
        width: contentLoader.width
        height: contentLoader.height

        readonly property real rawX: {
            if (root.resolvedZone === "top_right") return root.sceneWidth - root.mx - width
            if (root.resolvedZone === "center") return (root.sceneWidth - width) * 0.5
            return root.mx
        }
        readonly property real rawY: {
            if (root.resolvedZone === "bottom_left") return root.sceneHeight - root.my - height - 24 * root.s
            return root.my
        }

        x: Math.round(Math.max(root.safeMargin, Math.min(root.sceneWidth - width - root.safeMargin, rawX + root.driftX)))
        y: Math.round(Math.max(root.safeMargin, Math.min(root.sceneHeight - height - root.safeMargin, rawY + root.driftY)))

        // Feathered contrast halo (zero hard rectangle!)
        Rectangle {
            anchors.centerIn: parent
            width: parent.width + 64 * root.s
            height: parent.height + 44 * root.s
            radius: Math.min(width, height) * 0.5
            color: root.lightBg ? Qt.rgba(0.98, 0.97, 0.95, 0.24) : Qt.rgba(0.02, 0.03, 0.05, 0.20)
            opacity: root.subtle ? 0.55 : 0.85
        }

        Item {
            id: contentLoader
            width: Math.max(
                editorialCol.visible ? editorialCol.implicitWidth : 0,
                modernCol.visible ? modernCol.implicitWidth : 0,
                minimalCol.visible ? minimalCol.implicitWidth : 0,
                orbitalBox.visible ? orbitalBox.width : 0,
                sealBox.visible ? sealBox.width : 0
            )
            height: Math.max(
                editorialCol.visible ? editorialCol.implicitHeight : 0,
                modernCol.visible ? modernCol.implicitHeight : 0,
                minimalCol.visible ? minimalCol.implicitHeight : 0,
                orbitalBox.visible ? orbitalBox.height : 0,
                sealBox.visible ? sealBox.height : 0
            )

            // 1. EDITORIAL (Noto Serif Display Light + full-width hairline accent rule)
            Column {
                id: editorialCol
                visible: root.resolvedStyle === "editorial"
                spacing: Math.round(8 * root.s)

                Row {
                    anchors.horizontalCenter: root.resolvedZone === "center" ? parent.horizontalCenter : undefined
                    anchors.right: root.resolvedZone === "top_right" ? parent.right : undefined
                    spacing: Math.round(6 * root.s)

                    Text {
                        text: root.hourStr + ":" + root.minStr
                        color: root.inkColor
                        font.family: "Noto Serif Display, Georgia, Serif"
                        font.pixelSize: Math.round(82 * root.s)
                        font.weight: Font.Light
                        font.letterSpacing: 0.6 * root.s
                        font.features: ({ "tnum": 1, "lnum": 1 })
                        style: Text.Normal
                        renderType: Text.NativeRendering
                    }
                    Text {
                        visible: !root.use24h
                        text: root.ampmStr
                        color: root.secondaryInk
                        anchors.baseline: parent.children[0].baseline
                        font.family: "Inter Display, Inter, Sans"
                        font.pixelSize: Math.round(24 * root.s)
                        font.weight: Font.Medium
                        font.letterSpacing: 1.4 * root.s
                        renderType: Text.NativeRendering
                    }
                }

                Rectangle {
                    width: parent.implicitWidth
                    height: Math.max(1, Math.round(1.2 * root.s))
                    color: root.accentColor
                    opacity: 0.78
                }

                Text {
                    anchors.horizontalCenter: root.resolvedZone === "center" ? parent.horizontalCenter : undefined
                    anchors.right: root.resolvedZone === "top_right" ? parent.right : undefined
                    text: root.longDateStr
                    color: root.secondaryInk
                    font.family: "Inter Display, Inter, Sans"
                    font.pixelSize: Math.round(14.5 * root.s)
                    font.weight: Font.Medium
                    font.letterSpacing: 0.9 * root.s
                    renderType: Text.NativeRendering
                }
            }

            // 2. MODERN (Inter Display Light tight tracking + short accent bar)
            Column {
                id: modernCol
                visible: root.resolvedStyle === "modern"
                spacing: Math.round(7 * root.s)

                Row {
                    anchors.horizontalCenter: root.resolvedZone === "center" ? parent.horizontalCenter : undefined
                    anchors.right: root.resolvedZone === "top_right" ? parent.right : undefined
                    spacing: Math.round(6 * root.s)

                    Text {
                        text: root.hourStr + ":" + root.minStr
                        color: root.inkColor
                        font.family: "Inter Display, Inter, Sans"
                        font.pixelSize: Math.round(80 * root.s)
                        font.weight: Font.Light
                        font.letterSpacing: -1.6 * root.s
                        font.features: ({ "tnum": 1, "lnum": 1 })
                        renderType: Text.NativeRendering
                    }
                    Text {
                        visible: !root.use24h
                        text: root.ampmStr
                        color: root.secondaryInk
                        anchors.baseline: parent.children[0].baseline
                        font.family: "Inter Display, Inter, Sans"
                        font.pixelSize: Math.round(22 * root.s)
                        font.weight: Font.Medium
                        font.letterSpacing: 1.0 * root.s
                        renderType: Text.NativeRendering
                    }
                }

                Rectangle {
                    anchors.horizontalCenter: root.resolvedZone === "center" ? parent.horizontalCenter : undefined
                    anchors.right: root.resolvedZone === "top_right" ? parent.right : undefined
                    width: Math.round(36 * root.s)
                    height: Math.max(2, Math.round(2.0 * root.s))
                    radius: 1
                    color: root.accentColor
                    opacity: 0.90
                }

                Text {
                    anchors.horizontalCenter: root.resolvedZone === "center" ? parent.horizontalCenter : undefined
                    anchors.right: root.resolvedZone === "top_right" ? parent.right : undefined
                    text: root.longDateStr
                    color: root.secondaryInk
                    font.family: "Inter Display, Inter, Sans"
                    font.pixelSize: Math.round(14.5 * root.s)
                    font.weight: Font.Medium
                    font.letterSpacing: 0.45 * root.s
                    renderType: Text.NativeRendering
                }
            }

            // 3. ORBITAL (160*ds dial with 284-deg arc, 12-o'clock tick, smooth 60s bead)
            Item {
                id: orbitalBox
                visible: root.resolvedStyle === "orbital"
                width: Math.round(164 * root.ds)
                height: Math.round(164 * root.ds)

                Canvas {
                    id: orbitalCanvas
                    anchors.fill: parent
                    antialiasing: true
                    onPaint: {
                        var ctx = getContext("2d")
                        ctx.reset()
                        var cx = width * 0.5
                        var cy = height * 0.5
                        var r = 68 * root.ds
                        var sw = Math.max(1.2, 1.3 * root.ds)

                        // 284-degree open arc (gap +/-38 deg at bottom)
                        var startA = (90 + 38) * Math.PI / 180.0
                        var endA = (90 + 360 - 38) * Math.PI / 180.0
                        ctx.beginPath()
                        ctx.arc(cx, cy, r, startA, endA, false)
                        ctx.strokeStyle = Qt.rgba(root.inkColor.r, root.inkColor.g, root.inkColor.b, 0.34)
                        ctx.lineWidth = sw
                        ctx.lineCap = "round"
                        ctx.stroke()

                        // 12-o'clock accent tick
                        ctx.beginPath()
                        ctx.moveTo(cx, cy - r - 3.5 * root.ds)
                        ctx.lineTo(cx, cy - r + 4.5 * root.ds)
                        ctx.strokeStyle = Qt.rgba(root.accentColor.r, root.accentColor.g, root.accentColor.b, 0.85)
                        ctx.lineWidth = Math.max(1.4, 1.6 * root.ds)
                        ctx.stroke()

                        // Smooth 60s sweeping orbital bead
                        var beadA = -Math.PI * 0.5 + root.secFrac * Math.PI * 2.0
                        var bx = cx + Math.cos(beadA) * r
                        var by = cy + Math.sin(beadA) * r
                        var grad = ctx.createRadialGradient(bx, by, 0, bx, by, 8.5 * root.ds)
                        grad.addColorStop(0.0, Qt.rgba(root.accentColor.r, root.accentColor.g, root.accentColor.b, 0.55))
                        grad.addColorStop(1.0, Qt.rgba(root.accentColor.r, root.accentColor.g, root.accentColor.b, 0.0))
                        ctx.fillStyle = grad
                        ctx.beginPath()
                        ctx.arc(bx, by, 8.5 * root.ds, 0, Math.PI * 2.0)
                        ctx.fill()

                        ctx.fillStyle = root.accentColor
                        ctx.beginPath()
                        ctx.arc(bx, by, 2.7 * root.ds, 0, Math.PI * 2.0)
                        ctx.fill()
                    }
                }

                Text {
                    anchors.centerIn: parent
                    anchors.verticalCenterOffset: -4 * root.ds
                    text: root.hourPadded + ":" + root.minStr
                    color: root.inkColor
                    font.family: "Inter Display, Inter, Sans"
                    font.pixelSize: Math.round(35 * root.ds)
                    font.weight: Font.Light
                    font.letterSpacing: -0.5 * root.ds
                    font.features: ({ "tnum": 1, "lnum": 1 })
                    renderType: Text.NativeRendering
                }

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: Math.round(14 * root.ds)
                    text: root.orbitalDateStr
                    color: root.secondaryInk
                    font.family: "JetBrains Mono, Monospace"
                    font.pixelSize: Math.max(10, Math.round(11.2 * root.ds))
                    font.weight: Font.Medium
                    font.letterSpacing: 0.8 * root.ds
                    renderType: Text.NativeRendering
                }
            }

            // 4. TATEGAKI / SEAL (stacked Noto Serif numerals + vertical rule + hanko seal)
            Item {
                id: sealBox
                visible: root.resolvedStyle === "seal"
                width: Math.round(118 * root.ds)
                height: Math.round(158 * root.ds)

                Text {
                    x: Math.round(4 * root.ds)
                    y: Math.round(8 * root.ds)
                    width: Math.round(72 * root.ds)
                    horizontalAlignment: Text.AlignRight
                    text: root.hourPadded
                    color: root.inkColor
                    font.family: "Noto Serif Display, Georgia, Serif"
                    font.pixelSize: Math.round(54 * root.ds)
                    font.weight: Font.Medium
                    font.features: ({ "tnum": 1, "lnum": 1 })
                    renderType: Text.NativeRendering
                }

                Text {
                    x: Math.round(4 * root.ds)
                    y: Math.round(64 * root.ds)
                    width: Math.round(72 * root.ds)
                    horizontalAlignment: Text.AlignRight
                    text: root.minStr
                    color: Qt.rgba(root.inkColor.r, root.inkColor.g, root.inkColor.b, 0.92)
                    font.family: "Noto Serif Display, Georgia, Serif"
                    font.pixelSize: Math.round(54 * root.ds)
                    font.weight: Font.Medium
                    font.features: ({ "tnum": 1, "lnum": 1 })
                    renderType: Text.NativeRendering
                }

                Rectangle {
                    x: Math.round(88 * root.ds)
                    y: Math.round(16 * root.ds)
                    width: Math.max(1, Math.round(1.2 * root.ds))
                    height: Math.round(98 * root.ds)
                    color: root.secondaryInk
                    opacity: 0.48
                }

                // Hanko seal square
                Rectangle {
                    x: Math.round(85.5 * root.ds)
                    y: Math.round(120 * root.ds)
                    width: Math.round(6 * root.ds)
                    height: Math.round(6 * root.ds)
                    radius: 1
                    color: root.lightBg ? "#BD3629" : root.accentColor
                }

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: Math.round(134 * root.ds)
                    text: root.shortDateStr
                    color: root.secondaryInk
                    font.family: "Inter Display, Inter, Sans"
                    font.pixelSize: Math.max(11, Math.round(12.5 * root.ds))
                    font.weight: Font.Medium
                    font.letterSpacing: 0.4 * root.ds
                    renderType: Text.NativeRendering
                }
            }

            // 5. MINIMAL (compact typographic whisper)
            Column {
                id: minimalCol
                visible: root.resolvedStyle === "minimal"
                spacing: Math.round(5 * root.s)

                Row {
                    anchors.horizontalCenter: root.resolvedZone === "center" ? parent.horizontalCenter : undefined
                    anchors.right: root.resolvedZone === "top_right" ? parent.right : undefined
                    spacing: Math.round(5 * root.s)

                    Text {
                        text: root.hourStr + ":" + root.minStr
                        color: root.inkColor
                        font.family: "Inter Display, Inter, Sans"
                        font.pixelSize: Math.round(38 * root.s)
                        font.weight: Font.Normal
                        font.letterSpacing: -0.4 * root.s
                        font.features: ({ "tnum": 1, "lnum": 1 })
                        renderType: Text.NativeRendering
                    }
                    Text {
                        visible: !root.use24h
                        text: root.ampmStr
                        color: root.secondaryInk
                        anchors.baseline: parent.children[0].baseline
                        font.family: "Inter Display, Inter, Sans"
                        font.pixelSize: Math.round(13 * root.s)
                        font.weight: Font.Medium
                        renderType: Text.NativeRendering
                    }
                }

                Text {
                    anchors.horizontalCenter: root.resolvedZone === "center" ? parent.horizontalCenter : undefined
                    anchors.right: root.resolvedZone === "top_right" ? parent.right : undefined
                    text: root.shortDateStr
                    color: root.secondaryInk
                    font.family: "Inter Display, Inter, Sans"
                    font.pixelSize: Math.round(12.5 * root.s)
                    font.weight: Font.Medium
                    font.letterSpacing: 0.45 * root.s
                    renderType: Text.NativeRendering
                }
            }
        }
    }
}
