import QtQuick

/* Crisp resolution-independent vector icons for the Liquid Glass floating dock and recovery pill.
   Drawn on a 20x20 logical coordinate grid with anti-aliased rounded strokes — zero font-glyph ambiguity. */
Canvas {
    id: icon

    property string iconName: ""
    property color iconColor: "#FFFBF2"
    property int iconSize: 17

    implicitWidth: iconSize
    implicitHeight: iconSize
    width: iconSize
    height: iconSize
    antialiasing: true

    onIconNameChanged: requestPaint()
    onIconColorChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()

    onPaint: {
        var ctx = getContext("2d")
        ctx.reset()
        if (!iconName || width <= 0 || height <= 0) return

        ctx.scale(width / 20.0, height / 20.0)
        ctx.strokeStyle = iconColor
        ctx.fillStyle = iconColor
        ctx.lineCap = "round"
        ctx.lineJoin = "round"

        if (iconName === "search") {
            ctx.lineWidth = 1.85
            ctx.beginPath()
            ctx.arc(8.6, 8.6, 5.0, 0, Math.PI * 2)
            ctx.stroke()
            ctx.beginPath()
            ctx.moveTo(12.3, 12.3)
            ctx.lineTo(16.8, 16.8)
            ctx.stroke()
        } else if (iconName === "fullscreen") {
            ctx.lineWidth = 1.85
            ctx.beginPath()
            /* Top-left */
            ctx.moveTo(3.5, 7.6); ctx.lineTo(3.5, 3.5); ctx.lineTo(7.6, 3.5)
            /* Top-right */
            ctx.moveTo(12.4, 3.5); ctx.lineTo(16.5, 3.5); ctx.lineTo(16.5, 7.6)
            /* Bottom-right */
            ctx.moveTo(16.5, 12.4); ctx.lineTo(16.5, 16.5); ctx.lineTo(12.4, 16.5)
            /* Bottom-left */
            ctx.moveTo(7.6, 16.5); ctx.lineTo(3.5, 16.5); ctx.lineTo(3.5, 12.4)
            ctx.stroke()
        } else if (iconName === "fullscreen_exit") {
            ctx.lineWidth = 1.85
            ctx.beginPath()
            /* Top-left inward */
            ctx.moveTo(3.2, 7.6); ctx.lineTo(7.6, 7.6); ctx.lineTo(7.6, 3.2)
            /* Top-right inward */
            ctx.moveTo(16.8, 7.6); ctx.lineTo(12.4, 7.6); ctx.lineTo(12.4, 3.2)
            /* Bottom-right inward */
            ctx.moveTo(16.8, 12.4); ctx.lineTo(12.4, 12.4); ctx.lineTo(12.4, 16.8)
            /* Bottom-left inward */
            ctx.moveTo(3.2, 12.4); ctx.lineTo(7.6, 12.4); ctx.lineTo(7.6, 16.8)
            ctx.stroke()
        } else if (iconName === "shortcuts") {
            /* Outer subtle ring */
            ctx.lineWidth = 1.55
            ctx.beginPath()
            ctx.arc(10.0, 10.0, 7.6, 0, Math.PI * 2)
            ctx.stroke()
            /* Centered crisp question-mark hook */
            ctx.lineWidth = 1.75
            ctx.beginPath()
            ctx.arc(10.0, 7.7, 2.15, Math.PI * 1.08, Math.PI * 0.22, false)
            ctx.quadraticCurveTo(10.0, 10.2, 10.0, 11.45)
            ctx.stroke()
            /* Dot */
            ctx.beginPath()
            ctx.arc(10.0, 14.15, 1.05, 0, Math.PI * 2)
            ctx.fill()
        } else if (iconName === "restore_ui") {
            ctx.lineWidth = 1.9
            ctx.beginPath()
            ctx.moveTo(5.8, 10.6)
            ctx.lineTo(10.0, 6.2)
            ctx.lineTo(14.2, 10.6)
            ctx.stroke()
            ctx.lineWidth = 2.0
            ctx.beginPath()
            ctx.moveTo(4.6, 14.8)
            ctx.lineTo(15.4, 14.8)
            ctx.stroke()
        } else if (iconName === "media_play") {
            ctx.beginPath()
            ctx.moveTo(6.8, 4.4)
            ctx.lineTo(15.6, 10.0)
            ctx.lineTo(6.8, 15.6)
            ctx.closePath()
            ctx.fill()
        } else if (iconName === "media_pause") {
            ctx.fillRect(5.6, 4.4, 3.1, 11.2)
            ctx.fillRect(11.3, 4.4, 3.1, 11.2)
        } else if (iconName === "media_prev") {
            ctx.fillRect(4.3, 5.0, 2.1, 10.0)
            ctx.beginPath()
            ctx.moveTo(15.2, 5.0)
            ctx.lineTo(7.4, 10.0)
            ctx.lineTo(15.2, 15.0)
            ctx.closePath()
            ctx.fill()
        } else if (iconName === "media_next") {
            ctx.beginPath()
            ctx.moveTo(4.8, 5.0)
            ctx.lineTo(12.6, 10.0)
            ctx.lineTo(4.8, 15.0)
            ctx.closePath()
            ctx.fill()
            ctx.fillRect(13.6, 5.0, 2.1, 10.0)
        } else if (iconName === "music_note") {
            ctx.lineWidth = 1.75
            ctx.beginPath()
            ctx.moveTo(8.5, 14.2)
            ctx.lineTo(8.5, 5.4)
            ctx.lineTo(15.6, 4.2)
            ctx.lineTo(15.6, 12.6)
            ctx.stroke()
            ctx.beginPath()
            ctx.arc(6.6, 14.5, 2.1, 0, Math.PI * 2)
            ctx.fill()
            ctx.beginPath()
            ctx.arc(13.7, 13.0, 2.1, 0, Math.PI * 2)
            ctx.fill()
        } else if (iconName === "clock") {
            ctx.lineWidth = 1.65
            ctx.beginPath()
            ctx.arc(10.0, 10.0, 7.2, 0, Math.PI * 2)
            ctx.stroke()
            ctx.beginPath()
            ctx.moveTo(10.0, 10.0)
            ctx.lineTo(10.0, 5.8)
            ctx.moveTo(10.0, 10.0)
            ctx.lineTo(13.2, 11.6)
            ctx.stroke()
        } else if (iconName === "timer") {
            /* Crisp stopwatch / countdown timer icon */
            ctx.lineWidth = 1.7
            /* Top crown bar */
            ctx.beginPath()
            ctx.moveTo(7.8, 2.8)
            ctx.lineTo(12.2, 2.8)
            ctx.stroke()
            /* Small angled start button on top-right */
            ctx.beginPath()
            ctx.moveTo(14.5, 5.3)
            ctx.lineTo(15.9, 3.9)
            ctx.stroke()
            /* Main circular dial */
            ctx.beginPath()
            ctx.arc(10.0, 11.4, 6.2, 0, Math.PI * 2)
            ctx.stroke()
            /* Timer hand */
            ctx.beginPath()
            ctx.moveTo(10.0, 11.4)
            ctx.lineTo(10.0, 7.6)
            ctx.moveTo(10.0, 11.4)
            ctx.lineTo(12.6, 12.6)
            ctx.stroke()
        }
    }
}
