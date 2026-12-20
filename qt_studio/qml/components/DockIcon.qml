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
        }
    }
}
