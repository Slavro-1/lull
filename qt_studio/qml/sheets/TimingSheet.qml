import QtQuick
import QtQuick.Layouts
import LullStudio 1.0
import "../components"

/* Timing & Auto-Idle popover opened from the clock icon on the dock. */
Item {
    id: sheet

    required property var blurSource
    required property var sharpSource
    required property real sceneWidth
    required property real sceneHeight
    property bool isOpen: false
    property bool reducedTransparency: false
    property bool hovered: false

    readonly property bool idleEnabled: Boolean(studio.desktopState.idle_enabled)
    readonly property int idleMinutes: Number(studio.desktopState.idle_minutes || 10)
    readonly property int snoozeMinutes: Number(studio.desktopState.snooze_minutes || 0)
    readonly property string curSnoozeId: snoozeMinutes < 0 ? "forever"
        : (snoozeMinutes >= 90 ? "120" : (snoozeMinutes >= 45 ? "60" : (snoozeMinutes > 0 ? "30" : "off")))

    SpringValue {
        id: openSpring
        target: sheet.isOpen ? 1.0 : 0.0
        stiffness: sheet.isOpen ? 310 : 380
        dampingRatio: sheet.isOpen ? 0.90 : 1.00
    }

    width: Math.min(392, sceneWidth - 36)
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
        tintColor: Qt.rgba(0.063, 0.078, 0.110, 0.70)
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

        RowLayout {
            width: parent.width
            spacing: 8
            Column {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    text: "Timing & Auto-Idle"
                    color: "#FFFBF2"
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                    renderType: Text.NativeRendering
                }
                Text {
                    text: "Control when screensaver starts and how often scenes switch"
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

        Rectangle {
            width: parent.width
            implicitHeight: idleCol.implicitHeight + 24
            radius: 16
            color: Qt.rgba(1.0, 0.98, 0.94, 0.05)
            border.width: 1
            border.color: Qt.rgba(1.0, 0.97, 0.91, 0.12)

            Column {
                id: idleCol
                anchors.fill: parent
                anchors.margins: 12
                spacing: 11

                Text {
                    text: "AUTO-IDLE SCREENSAVER"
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
                        Text { text: "Start automatically when away"; color: "#FFFBF2"; font.pixelSize: 13; font.weight: Font.Medium; renderType: Text.NativeRendering }
                        Text { text: "Pauses automatically during videos and games"; color: Qt.rgba(0.84, 0.85, 0.88, 0.68); font.pixelSize: 11; renderType: Text.NativeRendering }
                    }
                    GlassSwitch {
                        checked: sheet.idleEnabled
                        onToggled: function(v) { studio.setIdleConfig(v, sheet.idleMinutes) }
                    }
                }

                Column {
                    width: parent.width
                    spacing: 10
                    visible: sheet.idleEnabled

                    Rectangle { width: parent.width; height: 1; color: Qt.rgba(1.0, 0.97, 0.91, 0.08) }

                    RowLayout {
                        width: parent.width
                        spacing: 10
                        Text { text: "Start after"; color: "#FFFBF2"; font.pixelSize: 13; font.weight: Font.Medium; Layout.fillWidth: true; renderType: Text.NativeRendering }
                        GlassSelect {
                            implicitWidth: 168
                            options: [
                                { id: 1,  label: "1 minute" },
                                { id: 3,  label: "3 minutes" },
                                { id: 5,  label: "5 minutes" },
                                { id: 10, label: "10 minutes" },
                                { id: 15, label: "15 minutes" },
                                { id: 30, label: "30 minutes" }
                            ]
                            currentValue: sheet.idleMinutes
                            onSelected: function(v) { studio.setIdleConfig(true, Number(v)) }
                        }
                    }

                    Column {
                        width: parent.width
                        spacing: 7

                        RowLayout {
                            width: parent.width
                            spacing: 8
                            Text {
                                text: "Pause auto-idle"
                                color: "#FFFBF2"
                                font.pixelSize: 13
                                font.weight: Font.Medium
                                Layout.fillWidth: true
                                renderType: Text.NativeRendering
                            }
                            Text {
                                visible: sheet.curSnoozeId !== "off"
                                text: sheet.curSnoozeId === "forever"
                                    ? "Paused until resumed"
                                    : ("Paused · " + (sheet.snoozeMinutes >= 60
                                        ? (Math.round(sheet.snoozeMinutes / 60) + "h")
                                        : (sheet.snoozeMinutes + "m")))
                                color: "#F6CE91"
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                                renderType: Text.NativeRendering
                            }
                        }

                        GlassSegmentControl {
                            width: parent.width
                            controlHeight: 34
                            fontSize: 12
                            options: [
                                { id: "off",     label: "Off" },
                                { id: "30",      label: "30m" },
                                { id: "60",      label: "1h" },
                                { id: "120",     label: "2h" },
                                { id: "forever", label: "Always" }
                            ]
                            currentValue: sheet.curSnoozeId
                            onSelected: function(v) { studio.applySnooze(String(v)) }
                        }
                    }
                }
            }
        }

        Rectangle {
            width: parent.width
            implicitHeight: rotCol.implicitHeight + 24
            radius: 16
            color: Qt.rgba(1.0, 0.98, 0.94, 0.05)
            border.width: 1
            border.color: Qt.rgba(1.0, 0.97, 0.91, 0.12)

            Column {
                id: rotCol
                anchors.fill: parent
                anchors.margins: 12
                spacing: 11

                RowLayout {
                    width: parent.width
                    Text {
                        text: "SCENE SWITCHING"
                        color: Qt.rgba(0.965, 0.808, 0.569, 0.82)
                        font.pixelSize: 11
                        font.weight: Font.Bold
                        font.letterSpacing: 1.1
                        Layout.fillWidth: true
                        renderType: Text.NativeRendering
                    }
                    GlassButton {
                        text: "Next Scene"
                        compact: true
                        buttonHeight: 24
                        fontSize: 11
                        horizontalPadding: 10
                        subtle: true
                        onClicked: studio.rotatePlaylistWorld()
                    }
                }

                RowLayout {
                    width: parent.width
                    spacing: 10
                    Text { text: "Mood playlist"; color: "#FFFBF2"; font.pixelSize: 13; font.weight: Font.Medium; Layout.fillWidth: true; renderType: Text.NativeRendering }
                    GlassSelect {
                        implicitWidth: 168
                        options: studio.playlistChoices
                        currentValue: String(studio.settings.playlist || "all")
                        onSelected: function(v) { studio.updateSettings({ playlist: v, day_arc: v === "day_arc" }) }
                    }
                }

                RowLayout {
                    width: parent.width
                    spacing: 10
                    Text { text: "Switch scene every"; color: "#FFFBF2"; font.pixelSize: 13; font.weight: Font.Medium; Layout.fillWidth: true; renderType: Text.NativeRendering }
                    GlassSelect {
                        implicitWidth: 168
                        options: [
                            { id: 0,  label: "Off" },
                            { id: 5,  label: "5 minutes" },
                            { id: 10, label: "10 minutes" },
                            { id: 20, label: "20 minutes" },
                            { id: 30, label: "30 minutes" }
                        ]
                        currentValue: Number(studio.settings.minutes !== undefined ? studio.settings.minutes : 10)
                        onSelected: function(v) { studio.setSetting("minutes", Number(v)) }
                    }
                }

                GlassSegmentControl {
                    width: parent.width
                    options: [
                        { id: "random",     label: "Shuffle" },
                        { id: "sequential", label: "In Order" },
                        { id: "day_arc",    label: "Time of Day" }
                    ]
                    currentValue: String(studio.settings.order || "random")
                    onSelected: function(v) { studio.updateSettings({ order: v, day_arc: v === "day_arc" }) }
                }
            }
        }
    }
}
