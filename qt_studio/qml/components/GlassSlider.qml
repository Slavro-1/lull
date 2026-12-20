import QtQuick
import LullStudio 1.0

/* Bespoke glowing champagne fader with expanding pearl thumb & instant click-to-seek. */
Item {
    id: slider

    property real from: 0.0
    property real to: 1.0
    property real value: 0.5
    property real stepSize: 0.0
    signal moved(real newValue)

    implicitWidth: 220
    implicitHeight: 28

    readonly property real norm: {
        var span = Math.max(1e-6, to - from)
        return Math.max(0.0, Math.min(1.0, (value - from) / span))
    }

    SpringValue {
        id: thumbSpring
        target: ma.pressed ? 1.0 : (ma.containsMouse ? 0.5 : 0.0)
        stiffness: 680
        dampingRatio: 0.78
    }

    function updateFromX(mx) {
        var pad = 10
        var usable = Math.max(1, width - pad * 2)
        var n = Math.max(0.0, Math.min(1.0, (mx - pad) / usable))
        var raw = from + n * (to - from)
        if (stepSize > 0.0) {
            raw = Math.round((raw - from) / stepSize) * stepSize + from
        }
        raw = Math.max(from, Math.min(to, raw))
        if (Math.abs(raw - value) > 1e-5) {
            moved(raw)
        }
    }

    /* Recessed dark obsidian rail */
    Rectangle {
        id: track
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        height: 5
        radius: 2.5
        color: Qt.rgba(1.0, 0.98, 0.94, 0.14)

        /* Active champagne fill */
        Rectangle {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: Math.max(height, parent.width * slider.norm)
            radius: height * 0.5
            color: "#F6CE91"
        }
    }

    /* Soft thumb halo on hover/drag */
    Rectangle {
        readonly property real r: 22 + 6 * thumbSpring.value
        width: r
        height: r
        radius: r * 0.5
        x: track.x + track.width * slider.norm - width * 0.5
        y: (slider.height - height) * 0.5
        color: Qt.rgba(0.965, 0.808, 0.569, 0.22 * thumbSpring.value)
    }

    /* Pearl thumb (16 -> 20 px on grab) */
    Rectangle {
        readonly property real sz: 16 + 4 * thumbSpring.value
        width: sz
        height: sz
        radius: sz * 0.5
        x: track.x + track.width * slider.norm - width * 0.5
        y: (slider.height - height) * 0.5
        color: "#FFFBF2"
        border.width: 1.5
        border.color: Qt.rgba(0.965, 0.808, 0.569, 0.45 + 0.45 * thumbSpring.value)
    }

    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onPressed: function(mouse) { slider.updateFromX(mouse.x) }
        onPositionChanged: function(mouse) { if (pressed) slider.updateFromX(mouse.x) }
    }
}
