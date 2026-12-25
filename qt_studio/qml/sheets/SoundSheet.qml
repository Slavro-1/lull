import QtQuick
import QtQuick.Layouts
import LullStudio 1.0
import "../components"

/* Bespoke Warm Optical Liquid Glass Soundscape Mixer:
   Now-Sounding hero card, glowing volume fader, 4 mood groups (20 procedural soundscapes),
   and progressive Layer 2 ambient bed disclosure. */
Item {
    id: sheet

    required property var blurSource
    required property var sharpSource
    required property real sceneWidth
    required property real sceneHeight
    property bool isOpen: false
    property bool reducedTransparency: false
    property bool hovered: false

    property bool layer2Expanded: false

    SpringValue {
        id: openSpring
        target: sheet.isOpen ? 1.0 : 0.0
        stiffness: sheet.isOpen ? 310 : 380
        dampingRatio: sheet.isOpen ? 0.90 : 1.00
    }

    SpringValue {
        id: l2Spring
        target: sheet.layer2Expanded ? 1.0 : 0.0
        stiffness: 420
        dampingRatio: 0.92
    }

    readonly property bool soundEnabled: Boolean(studio.settings.sound_enabled)
    readonly property real soundVol: Number(studio.settings.sound_volume !== undefined ? studio.settings.sound_volume : 0.45)
    readonly property string curPreset: String(studio.settings.sound_preset || "auto")
    readonly property string curLayer2: String(studio.settings.sound_layer2 || "none")
    readonly property real layer2Vol: Number(studio.settings.sound_layer2_volume !== undefined ? studio.settings.sound_layer2_volume : 0.35)

    function activePresetLabel() {
        if (curPreset === "auto") return studio.activeWorldSoundLabel
        for (var i = 0; i < studio.soundGroups.length; ++i) {
            var items = studio.soundGroups[i].items
            for (var j = 0; j < items.length; ++j) {
                if (items[j].id === curPreset) return items[j].label
            }
        }
        return curPreset
    }

    function layer2Label() {
        for (var i = 0; i < studio.layer2Choices.length; ++i) {
            if (studio.layer2Choices[i].id === curLayer2) return studio.layer2Choices[i].label
        }
        return curLayer2
    }

    width: Math.min(380, sceneWidth - 36)
    height: Math.min(sceneHeight - 116, 610)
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
        tintColor: Qt.rgba(0.063, 0.078, 0.110, 0.64)
        borderColor: Qt.rgba(1.0, 0.97, 0.91, 0.22)
        refractStrength: 4.6
        shadowStrength: 0.90
        reducedTransparency: sheet.reducedTransparency
    }

    HoverHandler {
        onHoveredChanged: sheet.hovered = hovered
    }

    MouseArea {
        anchors.fill: parent
        onClicked: function(mouse) { mouse.accepted = true }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18
        spacing: 12

        /* Header */
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Column {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    text: "Soundscape"
                    color: "#FFFBF2"
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                    renderType: Text.NativeRendering
                }
                Text {
                    text: "Real-instrument ambient music & nature beds"
                    color: Qt.rgba(0.84, 0.85, 0.88, 0.72)
                    font.pixelSize: 12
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

        /* Now-Sounding Hero Card */
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: heroCol.implicitHeight + 24
            radius: 18
            color: sheet.soundEnabled
                ? Qt.rgba(0.965, 0.808, 0.569, 0.10)
                : Qt.rgba(1.0, 0.98, 0.94, 0.05)
            border.width: 1
            border.color: sheet.soundEnabled
                ? Qt.rgba(0.965, 0.808, 0.569, 0.34)
                : Qt.rgba(1.0, 0.97, 0.91, 0.12)

            ColumnLayout {
                id: heroCol
                anchors.fill: parent
                anchors.margins: 12
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Column {
                        Layout.fillWidth: true
                        spacing: 2
                        Text {
                            text: sheet.activePresetLabel()
                            color: sheet.soundEnabled ? "#F6CE91" : "#FFFBF2"
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                            width: parent.width
                            renderType: Text.NativeRendering
                        }
                        Text {
                            text: sheet.curPreset === "auto"
                                ? "Following active world"
                                : "Custom soundscape locked"
                            color: Qt.rgba(0.84, 0.85, 0.88, 0.74)
                            font.pixelSize: 12
                            renderType: Text.NativeRendering
                        }
                    }

                    Rectangle {
                        visible: studio.audioDucked
                        implicitWidth: duckLbl.implicitWidth + 16
                        implicitHeight: 24
                        radius: 12
                        color: Qt.rgba(0.965, 0.808, 0.569, 0.18)
                        border.width: 1
                        border.color: Qt.rgba(0.965, 0.808, 0.569, 0.42)
                        Text {
                            id: duckLbl
                            anchors.centerIn: parent
                            text: "Quiet (music playing)"
                            color: "#F6CE91"
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            renderType: Text.NativeRendering
                        }
                    }

                    GlassSwitch {
                        checked: sheet.soundEnabled
                        onToggled: function(v) { studio.setSetting("sound_enabled", v) }
                    }
                }

                /* Master Volume */
                Column {
                    Layout.fillWidth: true
                    spacing: 2
                    RowLayout {
                        width: parent.width
                        Text {
                            text: "Volume"
                            color: "#D5D7DF"
                            font.pixelSize: 12
                            Layout.fillWidth: true
                            renderType: Text.NativeRendering
                        }
                        Text {
                            text: Math.round(sheet.soundVol * 100) + "%"
                            color: "#F6CE91"
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            renderType: Text.NativeRendering
                        }
                    }
                    GlassSlider {
                        width: parent.width
                        from: 0.0
                        to: 1.0
                        stepSize: 0.01
                        value: sheet.soundVol
                        onMoved: function(v) { studio.setSetting("sound_volume", Math.round(v * 1000) / 1000) }
                    }
                }

                /* Follow Active World toggle */
                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        text: "Follow active world"
                        color: "#FFFBF2"
                        font.pixelSize: 13
                        Layout.fillWidth: true
                        renderType: Text.NativeRendering
                    }
                    GlassSwitch {
                        checked: sheet.curPreset === "auto"
                        onToggled: function(v) {
                            if (v) studio.updateSettings({ sound_preset: "auto", sound_enabled: true })
                            else studio.updateSettings({ sound_preset: "window_rain", sound_enabled: true })
                        }
                    }
                }
            }
        }

        /* Grouped Procedural Soundscape Library */
        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: width
            contentHeight: libCol.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Column {
                id: libCol
                width: parent.width
                spacing: 12

                Repeater {
                    model: studio.soundGroups
                    delegate: Column {
                        required property var modelData
                        width: libCol.width
                        spacing: 6

                        Text {
                            text: modelData.title.toUpperCase()
                            color: Qt.rgba(0.965, 0.808, 0.569, 0.78)
                            font.pixelSize: 11
                            font.weight: Font.Bold
                            font.letterSpacing: 1.1
                            renderType: Text.NativeRendering
                        }

                        Repeater {
                            model: modelData.items
                            delegate: Item {
                                id: sRow
                                required property var modelData
                                width: libCol.width
                                height: 48
                                readonly property bool isCur: sheet.curPreset === modelData.id

                                SpringValue {
                                    id: rowScale
                                    target: rowMa.pressed ? 0.982 : 1.0
                                    stiffness: 700
                                    dampingRatio: 0.78
                                }

                                Rectangle {
                                    anchors.fill: parent
                                    radius: 13
                                    scale: rowScale.value
                                    color: sRow.isCur
                                        ? Qt.rgba(0.965, 0.808, 0.569, 0.18)
                                        : Qt.rgba(1.0, 0.98, 0.94, rowMa.containsMouse ? 0.08 : 0.03)
                                    border.width: 1
                                    border.color: sRow.isCur
                                        ? Qt.rgba(0.965, 0.808, 0.569, 0.44)
                                        : Qt.rgba(1.0, 0.97, 0.91, rowMa.containsMouse ? 0.16 : 0.07)

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 12
                                        spacing: 8

                                        Column {
                                            Layout.fillWidth: true
                                            spacing: 2

                                            Text {
                                                text: sRow.modelData.label
                                                color: sRow.isCur ? "#F6CE91" : "#FFFBF2"
                                                font.pixelSize: 13
                                                font.weight: sRow.isCur ? Font.DemiBold : Font.Medium
                                                elide: Text.ElideRight
                                                width: parent.width
                                                renderType: Text.NativeRendering
                                            }
                                            Text {
                                                text: sRow.modelData.desc
                                                color: Qt.rgba(0.84, 0.85, 0.88, 0.68)
                                                font.pixelSize: 11
                                                elide: Text.ElideRight
                                                width: parent.width
                                                renderType: Text.NativeRendering
                                            }
                                        }

                                        Rectangle {
                                            visible: sRow.isCur && sheet.soundEnabled
                                            implicitWidth: playingTag.implicitWidth + 12
                                            implicitHeight: 20
                                            radius: 10
                                            color: Qt.rgba(0.965, 0.808, 0.569, 0.22)
                                            border.width: 1
                                            border.color: Qt.rgba(0.965, 0.808, 0.569, 0.48)
                                            Text {
                                                id: playingTag
                                                anchors.centerIn: parent
                                                text: "Playing"
                                                color: "#F6CE91"
                                                font.pixelSize: 10
                                                font.weight: Font.DemiBold
                                                renderType: Text.NativeRendering
                                            }
                                        }
                                    }
                                }

                                MouseArea {
                                    id: rowMa
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: studio.updateSettings({ sound_preset: sRow.modelData.id, sound_enabled: true })
                                }
                            }
                        }
                    }
                }
            }
        }

        /* Progressive Layer 2 Ambient Bed Disclosure */
        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: Qt.rgba(1.0, 0.97, 0.91, 0.12)
        }

        Column {
            Layout.fillWidth: true
            spacing: 8

            Item {
                width: parent.width
                height: 30
                RowLayout {
                    anchors.fill: parent
                    Text {
                        text: sheet.curLayer2 !== "none"
                            ? ("Background layer · " + sheet.layer2Label())
                            : "Add background layer (rain, hearth…)"
                        color: sheet.curLayer2 !== "none" ? "#F6CE91" : "#FFFBF2"
                        font.pixelSize: 13
                        font.weight: Font.Medium
                        Layout.fillWidth: true
                        renderType: Text.NativeRendering
                    }
                    Text {
                        text: "▾"
                        color: "#D5D7DF"
                        font.pixelSize: 14
                        rotation: l2Spring.value * 180
                        renderType: Text.NativeRendering
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: sheet.layer2Expanded = !sheet.layer2Expanded
                }
            }

            Item {
                width: parent.width
                height: Math.max(0, l2Spring.value * l2Body.implicitHeight)
                clip: true
                visible: l2Spring.value > 0.01

                Column {
                    id: l2Body
                    width: parent.width
                    spacing: 8

                    Flow {
                        width: parent.width
                        spacing: 6
                        Repeater {
                            model: studio.layer2Choices
                            delegate: GlassButton {
                                required property var modelData
                                text: modelData.label
                                compact: true
                                fontSize: 12
                                buttonHeight: 30
                                horizontalPadding: 10
                                subtle: sheet.curLayer2 !== modelData.id
                                active: sheet.curLayer2 === modelData.id
                                onClicked: studio.setSetting("sound_layer2", modelData.id)
                            }
                        }
                    }

                    Column {
                        width: parent.width
                        visible: sheet.curLayer2 !== "none"
                        spacing: 2
                        RowLayout {
                            width: parent.width
                            Text {
                                text: "Background volume"
                                color: "#D5D7DF"
                                font.pixelSize: 12
                                Layout.fillWidth: true
                                renderType: Text.NativeRendering
                            }
                            Text {
                                text: Math.round(sheet.layer2Vol * 100) + "%"
                                color: "#F6CE91"
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                renderType: Text.NativeRendering
                            }
                        }
                        GlassSlider {
                            width: parent.width
                            from: 0.0
                            to: 1.0
                            stepSize: 0.01
                            value: sheet.layer2Vol
                            onMoved: function(v) { studio.setSetting("sound_layer2_volume", Math.round(v * 1000) / 1000) }
                        }
                    }
                }
            }
        }
    }
}
