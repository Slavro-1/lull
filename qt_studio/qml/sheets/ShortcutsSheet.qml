import QtQuick
import QtQuick.Layouts
import LullStudio 1.0
import "../components"

/* Warm Optical Liquid Glass Keyboard Shortcuts Reference (? or F1). */
Item {
    id: sheet

    required property var blurSource
    required property var sharpSource
    required property real sceneWidth
    required property real sceneHeight
    property bool isOpen: false
    property bool reducedTransparency: false
    property bool hovered: false

    SpringValue {
        id: openSpring
        target: sheet.isOpen ? 1.0 : 0.0
        stiffness: sheet.isOpen ? 340 : 400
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
        width: Math.min(580, sheet.sceneWidth - 48)
        height: Math.min(sheet.sceneHeight * 0.78, contentCol.implicitHeight + 44)
        x: Math.round((sheet.sceneWidth - width) * 0.5)
        y: Math.round((sheet.sceneHeight - height) * 0.5) + (1.0 - openSpring.value) * 16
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
            glassRadius: 26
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
            id: contentCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 22
            spacing: 16

            RowLayout {
                Layout.fillWidth: true
                Text { text: "Keyboard Shortcuts"; color: "#FFFBF2"; font.pixelSize: 19; font.weight: Font.DemiBold; Layout.fillWidth: true; renderType: Text.NativeRendering }
                GlassButton { text: "Done"; compact: true; subtle: true; onClicked: studio.closeSheets() }
            }

            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: 20
                rowSpacing: 12

                Repeater {
                    model: [
                        { key: "G",         label: "Browse Worlds" },
                        { key: "/  Ctrl+K", label: "Quick Jump & Commands" },
                        { key: "A",         label: "Soundscape Mixer" },
                        { key: "C",         label: "Look & Clocks" },
                        { key: "Ctrl+,",    label: "Settings" },
                        { key: "?  F1",     label: "Keyboard Shortcuts" },
                        { key: "←  →",      label: "Previous / Next World" },
                        { key: "S",         label: "Favorite Current World" },
                        { key: "H",         label: "Hide UI (Pure Canvas)" },
                        { key: "F  F11",    label: "Toggle Fullscreen" },
                        { key: "L",         label: "World Lab (GPU Profiler)" },
                        { key: "M",         label: "Performance Overlay" },
                        { key: "R",         label: "Reload World Shaders" },
                        { key: "Esc",       label: "Unwind Sheet / Mode / Close" },
                        { key: "Q  Ctrl+Q", label: "Close Lull Studio" }
                    ]
                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 10

                        Rectangle {
                            implicitWidth: keyLbl.implicitWidth + 16
                            implicitHeight: 26
                            radius: 8
                            color: Qt.rgba(0.965, 0.808, 0.569, 0.14)
                            border.width: 1
                            border.color: Qt.rgba(0.965, 0.808, 0.569, 0.36)
                            Text {
                                id: keyLbl
                                anchors.centerIn: parent
                                text: modelData.key
                                color: "#F6CE91"
                                font.family: "JetBrains Mono, monospace"
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                renderType: Text.NativeRendering
                            }
                        }

                        Text {
                            text: modelData.label
                            color: "#FFFBF2"
                            font.pixelSize: 13
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            renderType: Text.NativeRendering
                        }
                    }
                }
            }
        }
    }
}
