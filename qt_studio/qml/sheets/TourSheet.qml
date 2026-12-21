import QtQuick
import QtQuick.Layouts
import LullStudio 1.0
import "../components"

/* Interactive 4-Step Warm Optical Liquid Glass Welcome Tour
   (Ported & elevated from Lull's Tier-1 onboarding tutorial:
    Step 0: Welcome · Step 1: Set your rhythm · Step 2: Activate automatically · Step 3: Everything within reach). */
Item {
    id: sheet

    required property var blurSource
    required property var sharpSource
    required property real sceneWidth
    required property real sceneHeight
    property bool isOpen: false
    property bool reducedTransparency: false
    property bool hovered: false

    property int step: 0

    readonly property string curPlaylist: String(studio.settings.playlist || "all")
    readonly property int curRotateMin: Number(studio.settings.minutes !== undefined ? studio.settings.minutes : 10)
    readonly property bool idleEnabled: Boolean(studio.desktopState.idle_enabled)
    readonly property int idleMinutes: Number(studio.desktopState.idle_minutes || 13)
    readonly property bool soundEnabled: Boolean(studio.settings.sound_enabled)

    function finishTour() {
        studio.dismissWelcome()
        studio.closeSheets()
    }

    function nextStep() {
        if (step < 3) step += 1
        else finishTour()
    }

    function prevStep() {
        if (step > 0) step -= 1
    }

    onIsOpenChanged: {
        if (isOpen) {
            step = 0
            studio.refreshDesktopState()
            Qt.callLater(function() { tourKeyCatcher.forceActiveFocus() })
        }
    }

    SpringValue {
        id: openSpring
        target: sheet.isOpen ? 1.0 : 0.0
        stiffness: sheet.isOpen ? 320 : 400
        dampingRatio: sheet.isOpen ? 0.90 : 1.00
    }

    anchors.fill: parent
    visible: openSpring.value > 0.01

    /* Keyboard navigation inside the tour (Esc skips, Left/Right steps, Enter advances) */
    Item {
        id: tourKeyCatcher
        anchors.fill: parent
        Keys.onPressed: function(event) {
            if (!sheet.isOpen) return
            if (event.key === Qt.Key_Escape) {
                win.handleEscape(event.isAutoRepeat)
                event.accepted = true
            } else if (event.key === Qt.Key_Right || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                sheet.nextStep()
                event.accepted = true
            } else if (event.key === Qt.Key_Left) {
                sheet.prevStep()
                event.accepted = true
            }
        }
    }

    /* Soft obsidian backdrop scrim */
    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(0.02, 0.025, 0.04, 0.28 * openSpring.value)
        MouseArea {
            anchors.fill: parent
            onClicked: sheet.finishTour()
        }
    }

    Item {
        id: card
        width: Math.min(580, sheet.sceneWidth - 48)
        height: Math.min(468, sheet.sceneHeight * 0.84)
        x: Math.round((sheet.sceneWidth - width) * 0.5)
        y: Math.round((sheet.sceneHeight - height) * 0.5) + (1.0 - openSpring.value) * 20
        scale: 0.965 + 0.035 * openSpring.value
        opacity: Math.max(0.0, Math.min(1.0, openSpring.value * 1.35))

        LiquidGlass {
            anchors.fill: parent
            blurSource: sheet.blurSource
            sharpSource: sheet.sharpSource
            sceneWidth: sheet.sceneWidth
            sceneHeight: sheet.sceneHeight
            originX: card.x
            originY: card.y
            glassRadius: 28
            shadowPad: 54
            tintColor: Qt.rgba(0.058, 0.072, 0.104, 0.76)
            borderColor: Qt.rgba(1.0, 0.97, 0.91, 0.24)
            refractStrength: 3.8
            shadowStrength: 0.95
            reducedTransparency: sheet.reducedTransparency
        }

        HoverHandler { onHoveredChanged: sheet.hovered = hovered }
        MouseArea { anchors.fill: parent; onClicked: function(m) { m.accepted = true } }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 24
            spacing: 16

            /* Top Bar: 4 Interactive Progress Dots + Skip */
            RowLayout {
                Layout.fillWidth: true

                Row {
                    spacing: 8
                    Repeater {
                        model: 4
                        delegate: Item {
                            required property int index
                            readonly property bool isCur: sheet.step === index
                            readonly property bool isDone: index < sheet.step

                            SpringValue {
                                id: dotW
                                target: isCur ? 26.0 : 9.0
                                stiffness: 520
                                dampingRatio: 0.84
                            }

                            width: dotW.value
                            height: 22

                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                width: parent.width
                                height: 8
                                radius: 4
                                color: isCur
                                    ? "#F6CE91"
                                    : Qt.rgba(1.0, 0.98, 0.94, isDone ? 0.45 : 0.20)
                            }

                            MouseArea {
                                anchors.fill: parent
                                anchors.margins: -3
                                cursorShape: Qt.PointingHandCursor
                                onClicked: sheet.step = index
                            }
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                GlassButton {
                    text: "Skip"
                    compact: true
                    buttonHeight: 30
                    horizontalPadding: 14
                    onClicked: sheet.finishTour()
                }
            }

            /* Step Content Area */
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                /* ---------------- STEP 0: Welcome to Lull ---------------- */
                ColumnLayout {
                    anchors.fill: parent
                    visible: sheet.step === 0
                    spacing: 14

                    Item { Layout.fillHeight: true }

                    /* Refined Glowing Lull Emblem */
                    Item {
                        Layout.alignment: Qt.AlignHCenter
                        implicitWidth: 78
                        implicitHeight: 78

                        Rectangle {
                            anchors.centerIn: parent
                            width: 78
                            height: 78
                            radius: 39
                            color: Qt.rgba(0.965, 0.808, 0.569, 0.10)
                            border.width: 1
                            border.color: Qt.rgba(0.965, 0.808, 0.569, 0.34)
                        }
                        Rectangle {
                            anchors.centerIn: parent
                            width: 52
                            height: 52
                            radius: 26
                            color: Qt.rgba(0.965, 0.808, 0.569, 0.14)
                            border.width: 1.5
                            border.color: Qt.rgba(0.965, 0.808, 0.569, 0.62)
                        }
                        Rectangle {
                            anchors.centerIn: parent
                            width: 14
                            height: 14
                            radius: 7
                            color: "#F6CE91"
                        }
                    }

                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: "Welcome to Lull"
                        color: "#FFFBF2"
                        font.pixelSize: 28
                        font.weight: Font.DemiBold
                        renderType: Text.NativeRendering
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.leftMargin: 18
                        Layout.rightMargin: 18
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        text: "24 live OpenGL worlds, bespoke timepieces, and gentle soundscapes — built for calm focus on Linux."
                        color: "#D5D7DF"
                        font.pixelSize: 14
                        lineHeight: 1.35
                        renderType: Text.NativeRendering
                    }

                    Rectangle {
                        Layout.alignment: Qt.AlignHCenter
                        implicitWidth: noteLbl.implicitWidth + 28
                        implicitHeight: 32
                        radius: 16
                        color: Qt.rgba(0.965, 0.808, 0.569, 0.11)
                        border.width: 1
                        border.color: Qt.rgba(0.965, 0.808, 0.569, 0.30)

                        Text {
                            id: noteLbl
                            anchors.centerIn: parent
                            text: "Move your mouse anytime for controls · Press Esc to skip"
                            color: "#F6CE91"
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            renderType: Text.NativeRendering
                        }
                    }

                    Item { Layout.fillHeight: true }
                }

                /* ---------------- STEP 1: Set Your Rhythm ---------------- */
                ColumnLayout {
                    anchors.fill: parent
                    visible: sheet.step === 1
                    spacing: 14

                    Column {
                        Layout.fillWidth: true
                        spacing: 4
                        Text { text: "Set your rhythm"; color: "#FFFBF2"; font.pixelSize: 24; font.weight: Font.DemiBold; renderType: Text.NativeRendering }
                        Text { text: "Choose a curated playlist and how often worlds drift."; color: "#D5D7DF"; font.pixelSize: 14; renderType: Text.NativeRendering }
                    }

                    Column {
                        Layout.fillWidth: true
                        spacing: 8
                        Text {
                            text: "PLAYLIST"
                            color: Qt.rgba(0.965, 0.808, 0.569, 0.86)
                            font.pixelSize: 11
                            font.weight: Font.Bold
                            font.letterSpacing: 1.1
                            renderType: Text.NativeRendering
                        }
                        Flow {
                            width: parent.width
                            spacing: 8
                            Repeater {
                                model: [
                                    { id: "all",        label: "All Worlds" },
                                    { id: "day_arc",    label: "Day Arc" },
                                    { id: "deep_work",  label: "Deep Work" },
                                    { id: "late_night", label: "Late Night" },
                                    { id: "calm_focus", label: "Calm Focus" }
                                ]
                                delegate: GlassButton {
                                    required property var modelData
                                    text: modelData.label
                                    compact: true
                                    horizontalPadding: 14
                                    subtle: sheet.curPlaylist !== modelData.id
                                    active: sheet.curPlaylist === modelData.id
                                    onClicked: studio.updateSettings({ playlist: modelData.id, day_arc: modelData.id === "day_arc" })
                                }
                            }
                        }
                    }

                    Column {
                        Layout.fillWidth: true
                        spacing: 8
                        Text {
                            text: "ROTATION"
                            color: Qt.rgba(0.965, 0.808, 0.569, 0.86)
                            font.pixelSize: 11
                            font.weight: Font.Bold
                            font.letterSpacing: 1.1
                            renderType: Text.NativeRendering
                        }
                        RowLayout {
                            width: parent.width
                            spacing: 8
                            Repeater {
                                model: [
                                    { val: 0,  label: "Off" },
                                    { val: 5,  label: "5m" },
                                    { val: 10, label: "10m" },
                                    { val: 20, label: "20m" },
                                    { val: 30, label: "30m" }
                                ]
                                delegate: GlassButton {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    text: modelData.label
                                    compact: true
                                    subtle: sheet.curRotateMin !== modelData.val
                                    active: sheet.curRotateMin === modelData.val
                                    onClicked: studio.setSetting("minutes", modelData.val)
                                }
                            }
                        }
                    }

                    Item { Layout.fillHeight: true }
                }

                /* ---------------- STEP 2: Activate Automatically ---------------- */
                ColumnLayout {
                    anchors.fill: parent
                    visible: sheet.step === 2
                    spacing: 14

                    Column {
                        Layout.fillWidth: true
                        spacing: 4
                        Text { text: "Activate automatically"; color: "#FFFBF2"; font.pixelSize: 24; font.weight: Font.DemiBold; renderType: Text.NativeRendering }
                        Text {
                            width: parent.width
                            wrapMode: Text.WordWrap
                            text: "Launch Lull when you step away. Videos, games, and Snooze mode pause it automatically."
                            color: "#D5D7DF"
                            font.pixelSize: 14
                            lineHeight: 1.3
                            renderType: Text.NativeRendering
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 64
                        radius: 16
                        color: sheet.idleEnabled
                            ? Qt.rgba(0.965, 0.808, 0.569, 0.11)
                            : Qt.rgba(1.0, 0.98, 0.94, 0.05)
                        border.width: 1
                        border.color: sheet.idleEnabled
                            ? Qt.rgba(0.965, 0.808, 0.569, 0.36)
                            : Qt.rgba(1.0, 0.97, 0.91, 0.13)

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 16
                            anchors.rightMargin: 16
                            spacing: 12

                            Column {
                                Layout.fillWidth: true
                                spacing: 2
                                Text { text: "Enable Auto-Idle screensaver"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.DemiBold; renderType: Text.NativeRendering }
                                Text {
                                    text: sheet.idleEnabled ? "Armed when you step away" : "Manual launch only"
                                    color: sheet.idleEnabled ? "#F6CE91" : Qt.rgba(0.84, 0.85, 0.88, 0.70)
                                    font.pixelSize: 12
                                    renderType: Text.NativeRendering
                                }
                            }

                            GlassSwitch {
                                checked: sheet.idleEnabled
                                onToggled: function(v) { studio.setIdleConfig(v, sheet.idleMinutes) }
                            }
                        }
                    }

                    Column {
                        Layout.fillWidth: true
                        spacing: 8
                        opacity: sheet.idleEnabled ? 1.0 : 0.45

                        Text {
                            text: "IDLE DELAY"
                            color: Qt.rgba(0.965, 0.808, 0.569, 0.86)
                            font.pixelSize: 11
                            font.weight: Font.Bold
                            font.letterSpacing: 1.1
                            renderType: Text.NativeRendering
                        }
                        RowLayout {
                            width: parent.width
                            spacing: 8
                            Repeater {
                                model: [
                                    { val: 5,  label: "5m" },
                                    { val: 10, label: "10m" },
                                    { val: 13, label: "13m" },
                                    { val: 15, label: "15m" },
                                    { val: 30, label: "30m" }
                                ]
                                delegate: GlassButton {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    text: modelData.label
                                    compact: true
                                    subtle: !(sheet.idleEnabled && sheet.idleMinutes === modelData.val)
                                    active: sheet.idleEnabled && sheet.idleMinutes === modelData.val
                                    onClicked: studio.setIdleConfig(true, modelData.val)
                                }
                            }
                        }
                    }

                    Item { Layout.fillHeight: true }
                }

                /* ---------------- STEP 3: Everything Within Reach ---------------- */
                ColumnLayout {
                    anchors.fill: parent
                    visible: sheet.step === 3
                    spacing: 14

                    Text { text: "Everything within reach"; color: "#FFFBF2"; font.pixelSize: 24; font.weight: Font.DemiBold; renderType: Text.NativeRendering }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 10
                        rowSpacing: 10

                        Repeater {
                            model: [
                                { key: "G", label: "Worlds Gallery" },
                                { key: "/", label: "Quick Jump & Search" },
                                { key: "?", label: "Keyboard Shortcuts (H to Hide UI)" },
                                { key: "Q", label: "Close Studio (or Esc)" }
                            ]
                            delegate: Rectangle {
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: 46
                                radius: 13
                                color: Qt.rgba(1.0, 0.98, 0.94, 0.05)
                                border.width: 1
                                border.color: Qt.rgba(1.0, 0.97, 0.91, 0.13)

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    spacing: 10

                                    Rectangle {
                                        implicitWidth: 30
                                        implicitHeight: 24
                                        radius: 7
                                        color: Qt.rgba(0.965, 0.808, 0.569, 0.16)
                                        border.width: 1
                                        border.color: Qt.rgba(0.965, 0.808, 0.569, 0.38)
                                        Text {
                                            anchors.centerIn: parent
                                            text: modelData.key
                                            color: "#F6CE91"
                                            font.family: "JetBrains Mono, monospace"
                                            font.pixelSize: 12
                                            font.weight: Font.Bold
                                            renderType: Text.NativeRendering
                                        }
                                    }

                                    Text {
                                        text: modelData.label
                                        color: "#FFFBF2"
                                        font.pixelSize: 13
                                        font.weight: Font.Medium
                                        Layout.fillWidth: true
                                        renderType: Text.NativeRendering
                                    }
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 62
                        radius: 16
                        color: sheet.soundEnabled
                            ? Qt.rgba(0.965, 0.808, 0.569, 0.11)
                            : Qt.rgba(1.0, 0.98, 0.94, 0.05)
                        border.width: 1
                        border.color: sheet.soundEnabled
                            ? Qt.rgba(0.965, 0.808, 0.569, 0.36)
                            : Qt.rgba(1.0, 0.97, 0.91, 0.13)

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 16
                            anchors.rightMargin: 16
                            spacing: 12

                            Column {
                                Layout.fillWidth: true
                                spacing: 2
                                Text { text: "Gentle ambient soundscape"; color: "#FFFBF2"; font.pixelSize: 14; font.weight: Font.DemiBold; renderType: Text.NativeRendering }
                                Text {
                                    text: sheet.soundEnabled ? "Playing world-matched audio" : "Off · opt in anytime"
                                    color: sheet.soundEnabled ? "#F6CE91" : Qt.rgba(0.84, 0.85, 0.88, 0.70)
                                    font.pixelSize: 12
                                    renderType: Text.NativeRendering
                                }
                            }

                            GlassSwitch {
                                checked: sheet.soundEnabled
                                onToggled: function(v) { studio.setSetting("sound_enabled", v) }
                            }
                        }
                    }

                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: "Hover any dock icon for hints · Replay tour in Settings → Tools"
                        color: Qt.rgba(0.84, 0.85, 0.88, 0.68)
                        font.pixelSize: 12
                        renderType: Text.NativeRendering
                    }

                    Item { Layout.fillHeight: true }
                }
            }

            /* Footer Divider + Back / Next / Enter Studio */
            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: Qt.rgba(1.0, 0.97, 0.91, 0.12)
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                GlassButton {
                    text: "Back"
                    subtle: true
                    visible: sheet.step > 0
                    onClicked: sheet.prevStep()
                }

                Item { Layout.fillWidth: true }

                GlassButton {
                    text: sheet.step < 3 ? "Next" : "Enter Studio"
                    accent: true
                    horizontalPadding: 22
                    onClicked: sheet.nextStep()
                }
            }
        }
    }
}
