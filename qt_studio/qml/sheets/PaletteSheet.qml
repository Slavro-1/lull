import QtQuick
import QtQuick.Layouts
import LullStudio 1.0
import "../components"

/* Warm Optical Liquid Glass Quick Jump & Command Palette (/ or Ctrl+K). */
Item {
    id: sheet

    required property var blurSource
    required property var sharpSource
    required property real sceneWidth
    required property real sceneHeight
    property bool isOpen: false
    property bool reducedTransparency: false
    property bool hovered: false

    property string query: ""
    property int selectedIndex: 0
    property var items: []

    function rebuildItems() {
        var q = query.trim().toLowerCase()
        var out = []

        var cat = studio.catalog || []
        for (var i = 0; i < cat.length && out.length < 8; ++i) {
            var w = cat[i]
            var hay = (w.name + " " + w.id + " " + w.subtitle).toLowerCase()
            if (!q || hay.indexOf(q) >= 0) {
                out.push({ title: w.name, sub: w.subtitle, badge: "World", kind: "world", arg: w.id })
            }
        }

        var actions = [
            { title: "Browse Worlds",            sub: "Open the scene gallery (G)",                         arg: "sheet:worlds" },
            { title: "Soundscape Mixer",         sub: "Volume, ambient music & nature sounds (A)",          arg: "sheet:sound" },
            { title: "Look & Clocks",            sub: "Clock styles, placement & scene lighting (C)",       arg: "sheet:look" },
            { title: "Timer",                    sub: "Set a countdown timer with a gentle chime",          arg: "sheet:focus" },
            { title: "Settings",                 sub: "Scenes, weather sync, wallpaper & updates",          arg: "sheet:settings" },
            { title: "Toggle Ambient Music",     sub: "Mute or resume ambient music",                       arg: "cmd:sound_toggle" },
            { title: "Toggle Clock",             sub: "Show or hide clock on screen",                       arg: "cmd:clock_toggle" },
            { title: "Next Scene in Playlist",   sub: "Fade to the next scene now",                         arg: "cmd:rotate" },
            { title: "Clean Screen · Hide UI",   sub: "Move to bottom edge or press H / Esc to restore",    arg: "cmd:zen" },
            { title: "Toggle Fullscreen",        sub: "Fill the entire screen (F / F11)",                   arg: "cmd:fullscreen" },
            { title: "Timer: 25 min",            sub: "Start a 25-minute countdown timer",                  arg: "cmd:focus25" },
            { title: "Timer: 50 min",            sub: "Start a 50-minute countdown timer",                  arg: "cmd:focus50" },
            { title: "Pause Auto-Idle: 1 hour",  sub: "Pause automatic screensaver for 60 minutes",         arg: "cmd:snooze60" },
            { title: "Resume Auto-Idle",         sub: "Turn automatic screensaver back on",                 arg: "cmd:snooze_off" },
            { title: "Start Screensaver Now",    sub: "Launch fullscreen Lull screensaver",                 arg: "cmd:saver" },
            { title: "Check for Updates",        sub: "Check for a newer version of Lull",                  arg: "cmd:check_updates" },
            { title: "Advanced / Developer Lab", sub: "Performance stats & split-screen compare (L)",       arg: "sheet:lab" },
            { title: "Toggle Performance Stats", sub: "Show or hide live performance overlay (M)",          arg: "cmd:metrics" },
            { title: "Welcome Tour",             sub: "Replay the quick 4-step walkthrough",                arg: "sheet:tour" },
            { title: "Keyboard Shortcuts",       sub: "View all keyboard shortcuts (?)",                    arg: "sheet:shortcuts" },
            { title: "Close Lull Studio",        sub: "Save settings and quit (Q / Ctrl+Q)",                arg: "cmd:quit" }
        ]

        for (var j = 0; j < actions.length && out.length < 16; ++j) {
            var a = actions[j]
            if (!q || a.title.toLowerCase().indexOf(q) >= 0 || a.sub.toLowerCase().indexOf(q) >= 0) {
                out.push({ title: a.title, sub: a.sub, badge: "Action", kind: "action", arg: a.arg })
            }
        }

        items = out
        selectedIndex = 0
    }

    function executeItem(item) {
        if (!item) return
        studio.closeSheets()
        if (item.kind === "world") {
            studio.selectWorld(item.arg, true)
            return
        }
        var a = item.arg
        if (a.indexOf("sheet:") === 0) {
            studio.setActiveSheet(a.substring(6))
        } else if (a === "cmd:sound_toggle") {
            studio.setSetting("sound_enabled", !Boolean(studio.settings.sound_enabled))
        } else if (a === "cmd:clock_toggle") {
            studio.setClockMode(studio.clockMode === "off" ? "builtin" : "off")
        } else if (a === "cmd:metrics") {
            win.showMetrics = !win.showMetrics
        } else if (a === "cmd:rotate") {
            studio.rotatePlaylistWorld()
        } else if (a === "cmd:zen") {
            studio.toggleZen()
        } else if (a === "cmd:fullscreen") {
            studio.toggleFullscreen()
        } else if (a === "cmd:focus25") {
            studio.setFocusTimer(25)
        } else if (a === "cmd:focus50") {
            studio.setFocusTimer(50)
        } else if (a === "cmd:snooze60") {
            studio.applySnooze("60")
        } else if (a === "cmd:snooze_off") {
            studio.applySnooze("off")
        } else if (a === "cmd:saver") {
            studio.startScreensaver()
        } else if (a === "cmd:check_updates") {
            settingsSheet.activeTab = "tools"
            studio.setActiveSheet("settings")
            studio.checkForUpdates(true)
        } else if (a === "cmd:quit") {
            studio.quitApp()
        }
    }

    onIsOpenChanged: {
        if (isOpen) {
            palInput.text = ""
            query = ""
            rebuildItems()
            Qt.callLater(function() { palInput.forceActiveFocus() })
        } else {
            palInput.focus = false
        }
    }
    onQueryChanged: rebuildItems()

    SpringValue {
        id: openSpring
        target: sheet.isOpen ? 1.0 : 0.0
        stiffness: sheet.isOpen ? 360 : 420
        dampingRatio: sheet.isOpen ? 0.90 : 1.00
    }

    anchors.fill: parent
    visible: openSpring.value > 0.01

    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(0.02, 0.025, 0.04, 0.22 * openSpring.value)
        MouseArea { anchors.fill: parent; onClicked: studio.closeSheets() }
    }

    Item {
        id: box
        width: Math.min(540, sheet.sceneWidth - 48)
        height: Math.min(460, sheet.sceneHeight * 0.74)
        x: Math.round((sheet.sceneWidth - width) * 0.5)
        y: Math.round(sheet.sceneHeight * 0.14) + (1.0 - openSpring.value) * 16
        scale: 0.965 + 0.035 * openSpring.value
        opacity: Math.max(0.0, Math.min(1.0, openSpring.value * 1.4))

        LiquidGlass {
            anchors.fill: parent
            blurSource: sheet.blurSource
            sharpSource: sheet.sharpSource
            sceneWidth: sheet.sceneWidth
            sceneHeight: sheet.sceneHeight
            originX: box.x
            originY: box.y
            glassRadius: 24
            shadowPad: 54
            tintColor: Qt.rgba(0.058, 0.072, 0.104, 0.76)
            borderColor: Qt.rgba(1.0, 0.97, 0.91, 0.24)
            refractStrength: 3.6
            shadowStrength: 0.95
            reducedTransparency: sheet.reducedTransparency
        }

        HoverHandler { onHoveredChanged: sheet.hovered = hovered }
        MouseArea { anchors.fill: parent; onClicked: function(m) { m.accepted = true } }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 12

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 44
                radius: 14
                color: Qt.rgba(1.0, 0.98, 0.94, 0.07)
                border.width: 1
                border.color: Qt.rgba(0.965, 0.808, 0.569, 0.44)

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    spacing: 10

                    DockIcon { iconName: "search"; iconSize: 17; iconColor: "#F6CE91" }

                    TextInput {
                        id: palInput
                        Layout.fillWidth: true
                        color: "#FFFBF2"
                        selectionColor: Qt.rgba(0.965, 0.808, 0.569, 0.35)
                        selectedTextColor: "#FFFBF2"
                        font.pixelSize: 15
                        clip: true
                        onTextChanged: sheet.query = text
                        Keys.onEscapePressed: function(event) {
                            win.handleEscape(event.isAutoRepeat)
                            event.accepted = true
                        }
                        Keys.onDownPressed: {
                            if (sheet.items.length > 0) sheet.selectedIndex = (sheet.selectedIndex + 1) % sheet.items.length
                        }
                        Keys.onUpPressed: {
                            if (sheet.items.length > 0) sheet.selectedIndex = (sheet.selectedIndex - 1 + sheet.items.length) % sheet.items.length
                        }
                        Keys.onReturnPressed: {
                            if (sheet.selectedIndex >= 0 && sheet.selectedIndex < sheet.items.length) {
                                sheet.executeItem(sheet.items[sheet.selectedIndex])
                            }
                        }

                        Text {
                            anchors.fill: parent
                            verticalAlignment: Text.AlignVCenter
                            text: "Jump to any world or command…"
                            color: Qt.rgba(0.84, 0.85, 0.88, 0.52)
                            font.pixelSize: 15
                            visible: palInput.text.length === 0
                            renderType: Text.NativeRendering
                        }
                    }

                    Rectangle {
                        implicitWidth: escLbl.implicitWidth + 12
                        implicitHeight: 22
                        radius: 6
                        color: escMa.containsMouse ? Qt.rgba(1.0, 0.98, 0.94, 0.12) : "transparent"
                        Text {
                            id: escLbl
                            anchors.centerIn: parent
                            text: "ESC"
                            color: escMa.containsMouse ? "#FFFBF2" : Qt.rgba(0.84, 0.85, 0.88, 0.55)
                            font.family: "JetBrains Mono, monospace"
                            font.pixelSize: 11
                            font.weight: Font.Bold
                            renderType: Text.NativeRendering
                        }
                        MouseArea {
                            id: escMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: studio.closeSheets()
                        }
                    }
                }
            }

            ListView {
                id: palList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 4
                model: sheet.items
                currentIndex: sheet.selectedIndex

                delegate: Rectangle {
                    required property var modelData
                    required property int index
                    width: palList.width
                    height: 50
                    radius: 12
                    readonly property bool isSel: index === sheet.selectedIndex
                    color: isSel
                        ? Qt.rgba(0.965, 0.808, 0.569, 0.18)
                        : (itemMa.containsMouse ? Qt.rgba(1.0, 0.98, 0.94, 0.08) : "transparent")
                    border.width: isSel ? 1 : 0
                    border.color: Qt.rgba(0.965, 0.808, 0.569, 0.42)

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 10

                        Column {
                            Layout.fillWidth: true
                            spacing: 2
                            Text {
                                text: modelData.title
                                color: isSel ? "#F6CE91" : "#FFFBF2"
                                font.pixelSize: 14
                                font.weight: isSel ? Font.DemiBold : Font.Medium
                                elide: Text.ElideRight
                                width: parent.width
                                renderType: Text.NativeRendering
                            }
                            Text {
                                text: modelData.sub
                                color: Qt.rgba(0.84, 0.85, 0.88, 0.68)
                                font.pixelSize: 11
                                elide: Text.ElideRight
                                width: parent.width
                                renderType: Text.NativeRendering
                            }
                        }

                        Rectangle {
                            implicitWidth: badgeLbl.implicitWidth + 14
                            implicitHeight: 22
                            radius: 11
                            color: Qt.rgba(1.0, 0.98, 0.94, 0.07)
                            Text {
                                id: badgeLbl
                                anchors.centerIn: parent
                                text: modelData.badge
                                color: "#D5D7DF"
                                font.pixelSize: 11
                                renderType: Text.NativeRendering
                            }
                        }
                    }

                    MouseArea {
                        id: itemMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onEntered: sheet.selectedIndex = index
                        onClicked: sheet.executeItem(modelData)
                    }
                }
            }
        }
    }
}
