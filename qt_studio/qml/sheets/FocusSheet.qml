import QtQuick
import QtQuick.Layouts
import LullStudio 1.0
import "../components"

/* Dedicated Warm Optical Liquid Glass Focus Timer Sheet (Pomodoro & Calm Work Sessions):
   Clear purpose, preset session lengths, optional distraction-free clean screen & auto-music,
   live progress bar, Pause/Resume/Stop, and gentle break handoff. */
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
    property bool hideDistractions: true
    property bool autoPlayMusic: true

    SpringValue {
        id: openSpring
        target: sheet.isOpen ? 1.0 : 0.0
        stiffness: sheet.isOpen ? 310 : 380
        dampingRatio: sheet.isOpen ? 0.90 : 1.00
    }

    width: Math.min(388, sceneWidth - 36)
    height: Math.min(sceneHeight - 116, bodyCol.implicitHeight + 36)
    x: 20 - (1.0 - openSpring.value) * 44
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
                    text: "Focus Timer"
                    color: "#FFFBF2"
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                    renderType: Text.NativeRendering
                }
                Text {
                    text: "Work in calm timed blocks with a soft bell for breaks"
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

        /* Session Rhythm Indicator (Pomodoro 1 of 4) */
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
                                ? (studio.focusIsBreak ? "Break finished!" : "Focus complete — nice work!")
                                : (studio.focusActive
                                    ? (studio.focusPaused ? "Session paused" : (studio.focusIsBreak ? "Taking a short break" : ("Focus · Session " + studio.focusSessionNumber + " of 4")))
                                    : ("Session " + studio.focusSessionNumber + " of 4"))
                            color: "#FFFBF2"
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            renderType: Text.NativeRendering
                        }
                        Text {
                            text: studio.focusCompleted
                                ? (studio.focusIsBreak ? "Ready to start your next focus block?" : "Step away, stretch, or start a 5-minute break")
                                : (studio.focusActive
                                    ? "Live timer stays visible on screen until time's up"
                                    : (sheet.selectedMins + " min focus → 5 min break"))
                            color: Qt.rgba(0.84, 0.85, 0.88, 0.72)
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            width: parent.width
                            renderType: Text.NativeRendering
                        }
                    }

                    Text {
                        text: studio.focusActive ? studio.focusTimeText : (sheet.selectedMins + ":00")
                        color: studio.focusIsBreak ? "#8CE0C3" : "#F6CE91"
                        font.pixelSize: 24
                        font.weight: Font.DemiBold
                        renderType: Text.NativeRendering
                    }
                }

                /* Progress Bar when active */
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
                        color: studio.focusIsBreak ? "#8CE0C3" : "#F6CE91"
                        Behavior on width { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
                    }
                }

                /* Idle Controls: Duration Picker + Start Button */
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
                        text: "Start " + sheet.selectedMins + "-Minute Focus"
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
                        text: "End Session"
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
                        visible: !studio.focusIsBreak
                        text: "Start 5m Break"
                        compact: true
                        accent: true
                        onClicked: studio.startFocusBreak(5)
                    }
                    GlassButton {
                        Layout.fillWidth: true
                        text: "Done"
                        compact: true
                        subtle: !studio.focusIsBreak
                        accent: studio.focusIsBreak
                        onClicked: studio.dismissFocusComplete()
                    }
                }
            }
        }

        /* Focus Mode Automations (makes Focus actually DO something!) */
        Column {
            width: parent.width
            spacing: 10
            visible: !studio.focusActive && !studio.focusCompleted

            Text {
                text: "WHILE FOCUSING"
                color: Qt.rgba(0.965, 0.808, 0.569, 0.82)
                font.pixelSize: 11
                font.weight: Font.Bold
                font.letterSpacing: 1.1
                renderType: Text.NativeRendering
            }

            RowLayout {
                width: parent.width
                spacing: 10
                Column {
                    Layout.fillWidth: true
                    spacing: 1
                    Text { text: "Clean screen while focusing"; color: "#FFFBF2"; font.pixelSize: 13; font.weight: Font.Medium; renderType: Text.NativeRendering }
                    Text { text: "Auto-hide menus so only the scene & timer stay visible"; color: Qt.rgba(0.84, 0.85, 0.88, 0.68); font.pixelSize: 11; wrapMode: Text.WordWrap; width: parent.width; renderType: Text.NativeRendering }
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
                    Text { text: "Play ambient music automatically"; color: "#FFFBF2"; font.pixelSize: 13; font.weight: Font.Medium; renderType: Text.NativeRendering }
                    Text { text: "Turns on Lull's soundscape when your session starts"; color: Qt.rgba(0.84, 0.85, 0.88, 0.68); font.pixelSize: 11; wrapMode: Text.WordWrap; width: parent.width; renderType: Text.NativeRendering }
                }
                GlassSwitch {
                    checked: sheet.autoPlayMusic
                    onToggled: function(v) { sheet.autoPlayMusic = v }
                }
            }
        }
    }
}
