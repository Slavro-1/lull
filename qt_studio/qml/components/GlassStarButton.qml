import QtQuick
import LullStudio 1.0

/* Tactile favorite star with 0.84 -> 1.12 -> 1.0 spring pop & warm gold bloom. */
Item {
    id: starBtn

    property bool starred: false
    property int buttonSize: 30
    readonly property bool hovered: starMa.containsMouse
    signal clicked()

    implicitWidth: buttonSize
    implicitHeight: buttonSize

    SpringValue {
        id: popSpring
        target: starMa.pressed ? 0.84 : (starMa.containsMouse ? 1.08 : 1.0)
        stiffness: 760
        dampingRatio: 0.62
    }

    onStarredChanged: {
        if (starred) {
            popSpring.snapTo(1.24)
            popSpring.target = 1.0
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: width * 0.5
        scale: popSpring.value
        color: starBtn.starred
            ? Qt.rgba(0.965, 0.808, 0.569, 0.24)
            : Qt.rgba(0.05, 0.06, 0.09, starMa.containsMouse ? 0.72 : 0.48)
        border.width: 1
        border.color: starBtn.starred
            ? Qt.rgba(0.965, 0.808, 0.569, 0.58)
            : Qt.rgba(1.0, 0.97, 0.91, 0.20)

        Text {
            anchors.centerIn: parent
            text: starBtn.starred ? "★" : "☆"
            color: starBtn.starred ? "#F6CE91" : "#FFFBF2"
            font.pixelSize: Math.round(starBtn.buttonSize * 0.53)
            renderType: Text.NativeRendering
        }
    }

    MouseArea {
        id: starMa
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: starBtn.clicked()
    }
}
