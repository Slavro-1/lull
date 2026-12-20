import QtQuick
import LullStudio 1.0

/* Bespoke 46x26 glowing champagne switch with velocity-squishing pearl thumb. */
Item {
    id: sw
    property bool checked: false
    signal toggled(bool value)

    implicitWidth: 46
    implicitHeight: 26

    SpringValue {
        id: slideSpring
        target: sw.checked ? 1.0 : 0.0
        stiffness: 640
        dampingRatio: 0.78
    }

    SpringValue {
        id: pressSpring
        target: ma.pressed ? 1.0 : 0.0
        stiffness: 780
        dampingRatio: 0.82
    }

    readonly property real t: Math.max(0.0, Math.min(1.0, slideSpring.value))
    readonly property real stretch: Math.min(3.5, Math.abs(slideSpring.velocity) * 0.25 + pressSpring.value * 2.5)

    Rectangle {
        anchors.fill: parent
        radius: height * 0.5
        color: Qt.rgba(
            0.12 + (0.965 - 0.12) * sw.t * 0.42,
            0.14 + (0.808 - 0.14) * sw.t * 0.42,
            0.19 + (0.569 - 0.19) * sw.t * 0.42,
            0.68 + 0.22 * sw.t
        )
        border.width: 1
        border.color: Qt.rgba(
            0.965,
            0.808 + (1.0 - sw.t) * 0.15,
            0.569 + (1.0 - sw.t) * 0.34,
            0.18 + 0.44 * sw.t
        )

        /* Soft champagne interior bloom when active */
        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            radius: height * 0.5
            color: Qt.rgba(0.965, 0.808, 0.569, 0.22 * sw.t)
        }

        /* Tactile pearl thumb */
        Rectangle {
            readonly property real baseSize: 20
            width: baseSize + sw.stretch
            height: baseSize
            radius: 10
            y: 3
            x: 3 + (parent.width - width - 6) * sw.t
            color: sw.checked ? "#FFFBF2" : "#D5D7DF"
            border.width: 1
            border.color: Qt.rgba(1.0, 1.0, 1.0, 0.40)
        }
    }

    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: sw.toggled(!sw.checked)
    }
}
