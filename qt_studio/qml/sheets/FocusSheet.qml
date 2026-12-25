import QtQuick
import QtQuick.Layouts
import LullStudio 1.0
import "../components"

/* Simple, Clean Countdown Timer Sheet:
   Opens from the stopwatch icon on the right side of the dock.
   Pick a duration, optionally hide menus or play music, and get a soft chime when time's up. */
Item {
    id: sheet

    required property var blurSource
    required property var sharpSource
    required property real sceneWidth
    required property real sceneHeight
    property bool isOpen: false
    property bool reducedTransparency: false
    property bool hovered: false

    property int selectedMins: 25
    property bool hideDistractions: false
    property bool autoPlayMusic: false

    SpringValue {
        id: openSpring
        target: sheet.isOpen ? 1.0 : 0.0
        stiffness: sheet.isOpen ? 310 : 380
        dampingRatio: sheet.isOpen ? 0.90 : 1.00
    }

    width: Math.min(368, sceneWidth - 36)
    height: Math.min(sceneHeight - 116, bodyCol.implicitHeight + 36)
    x: sceneWidth - width - 20 + (1.0 - openSpring.value) * 44
    y: Math.round((sceneHeight - height - 56) * 0.5)
    opacity: Math.max(0.0, Math.min(1.0, openSpring.value * 1.35))
    visible: openSpring.value > 0.01

    LiquidGlass {
        anchors.fill: parent
        blurSource: sheet.blurSource
        sharpSource: sheet.sharpSource
        sceneWidth: sheet.sceneWidth
        sceneHeight: sheet.sceneHeight
        originX: sheet.x
        originY: sheet.y
        glassRadius: 26
        shadowPad: 48
        tintColor: Qt.rgba(0.063, 0.078, 0.110, 0.68)
        borderColor: Qt.rgba(1.0, 0.97, 0.91, 0.22)
        refractStrength: 4.4
        shadowStrength: 0.90
        reducedTransparency: sheet.reducedTransparency
    }

    HoverHandler { onHoveredChanged: sheet.hovered = hovered }
    MouseArea { anchors.fill: parent; onClicked: function(m) { m.accepted = true } }

    Column {
        id: bodyCol
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 18
        spacing: 14

        /* Header */
        RowLayout {
            width: parent.width
            spacing: 8
            Column {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    text: "Timer"
                    color: "#FFFBF2"
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                    renderType: Text.NativeRendering
                }
                Text {
                    text: "Set a countdown — Lull plays a soft chime when time's up"
                    color: Qt.rgba(0.84, 0.85, 0.88, 0.74)
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                    width: parent.width
                    renderType: Text.NativeRendering
                }
            }
            GlassButton {
                text: "Close"
                compact: true
                subtle: true
                onClicked: studio.closeSheets()
            }
        }

        /* Timer Display & Controls */
        Rectangle {
            width: parent.width
            implicitHeight: statusCol.implicitHeight + 24
            radius: 16
            color: (studio.focusActive || studio.focusCompleted)
                ? Qt.rgba(0.965, 0.808, 0.569, 0.11)
                : Qt.rgba(1.0, 0.98, 0.94, 0.05)
            border.width: 1
            border.color: (studio.focusActive || studio.focusCompleted)
                ? Qt.rgba(0.965, 0.808, 0.569, 0.36)
                : Qt.rgba(1.0, 0.97, 0.91, 0.12)

            Column {
                id: statusCol
                anchors.fill: parent
                anchors.margins: 12
                spacing: 10

                RowLayout {
                    width: parent.width
                    spacing: 8

                    Column {
                        Layout.fillWidth: true
                        spacing: 2
                        Text {
                            text: studio.focusCompleted
                                ? "Time's up!"
                                : (studio.focusActive
                                    ? (studio.focusPaused ? "Timer paused" : "Counting down")
                                    : "Choose a length")
                            color: "#FFFBF2"
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            renderType: Text.NativeRendering
                        }
                        Text {
                            text: studio.focusCompleted
                                ? "Your timer finished"
                                : (studio.focusActive
                                    ? "Stays visible in the top-right corner"
                                    : "Rings gently when it reaches 00:00")
                            color: Qt.rgba(0.84, 0.85, 0.88, 0.72)
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            width: parent.width
                            renderType: Text.NativeRendering
                        }
                    }

                    Text {
                        text: studio.focusActive ? studio.focusTimeText : (sheet.selectedMins + ":00")
                        color: "#F6CE91"
                        font.pixelSize: 24
                        font.weight: Font.DemiBold
                        renderType: Text.NativeRendering
                    }
                }

                /* Progress Bar while running */
                Rectangle {
                    visible: studio.focusActive
                    width: parent.width
                    height: 5
                    radius: 2.5
                    color: Qt.rgba(1.0, 0.98, 0.94, 0.12)
                    Rectangle {
                        width: Math.max(8, parent.width * Math.min(1.0, studio.focusProgress))
                        height: parent.height
                        radius: parent.radius
                        color: "#F6CE91"
                        Behavior on width { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
                    }
                }

                /* Idle Controls */
                Column {
                    visible: !studio.focusActive && !studio.focusCompleted
                    width: parent.width
                    spacing: 10

                    GlassSegmentControl {
                        width: parent.width
                        options: [
                            { id: 15, label: "15 min" },
                            { id: 25, label: "25 min" },
                            { id: 45, label: "45 min" },
                            { id: 60, label: "60 min" }
                        ]
                        currentValue: sheet.selectedMins
                        onSelected: function(v) { sheet.selectedMins = Number(v) }
                    }

                    GlassButton {
                        width: parent.width
                        text: "Start " + sheet.selectedMins + "-Minute Timer"
                        accent: true
                        onClicked: studio.startFocusSession(sheet.selectedMins, sheet.hideDistractions, sheet.autoPlayMusic)
                    }
                }

                /* Active Controls */
                RowLayout {
                    visible: studio.focusActive
                    width: parent.width
                    spacing: 8

                    GlassButton {
                        Layout.fillWidth: true
                        text: studio.focusPaused ? "Resume" : "Pause"
                        compact: true
                        accent: studio.focusPaused
                        subtle: !studio.focusPaused
                        onClicked: studio.toggleFocusPause()
                    }
                    GlassButton {
                        Layout.fillWidth: true
                        text: "Stop"
                        compact: true
                        subtle: true
                        onClicked: studio.stopFocusTimer()
                    }
                }

                /* Completed Controls */
                RowLayout {
                    visible: studio.focusCompleted
                    width: parent.width
                    spacing: 8

                    GlassButton {
                        Layout.fillWidth: true
                        text: "+5 min"
                        compact: true
                        subtle: true
                        onClicked: studio.startFocusBreak(5)
                    }
                    GlassButton {
                        Layout.fillWidth: true
                        text: "Done"
                        compact: true
                        accent: true
                        onClicked: studio.dismissFocusComplete()
                    }
                }
            }
        }

        /* Simple Optional Extras */
        Column {
            width: parent.width
            spacing: 10
            visible: !studio.focusActive && !studio.focusCompleted

            RowLayout {
                width: parent.width
                spacing: 10
                Column {
                    Layout.fillWidth: true
                    spacing: 1
                    Text { text: "Hide menus while running"; color: "#FFFBF2"; font.pixelSize: 13; font.weight: Font.Medium; renderType: Text.NativeRendering }
                    Text { text: "Keep only the scene and timer on screen"; color: Qt.rgba(0.84, 0.85, 0.88, 0.68); font.pixelSize: 11; wrapMode: Text.WordWrap; width: parent.width; renderType: Text.NativeRendering }
                }
                GlassSwitch {
                    checked: sheet.hideDistractions
                    onToggled: function(v) { sheet.hideDistractions = v }
                }
            }

            RowLayout {
                width: parent.width
                spacing: 10
                Column {
                    Layout.fillWidth: true
                    spacing: 1
                    Text { text: "Play ambient music"; color: "#FFFBF2"; font.pixelSize: 13; font.weight: Font.Medium; renderType: Text.NativeRendering }
                    Text { text: "Turn on background music when the timer starts"; color: Qt.rgba(0.84, 0.85, 0.88, 0.68); font.pixelSize: 11; wrapMode: Text.WordWrap; width: parent.width; renderType: Text.NativeRendering }
                }
                GlassSwitch {
                    checked: sheet.autoPlayMusic
                    onToggled: function(v) { sheet.autoPlayMusic = v }
                }
            }
        }
    }
}
