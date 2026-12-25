import QtQuick
import QtQuick.Layouts
import QtQuick.Dialogs
import LullStudio 1.0
import "../components"

/* Taller slide-up Warm Liquid Glass Worlds Drawer:
   2 complete rows of 4 cards by default (~58% height), expandable to ~82% via top handle,
   with mood collections, live inline search, rounded shader masks, and animated favorite stars. */
Item {
    id: sheet

    required property var blurSource
    required property var sharpSource
    required property real sceneWidth
    required property real sceneHeight
    property bool isOpen: false
    property bool reducedTransparency: false
    property bool hovered: false

    property string activeMood: "all"
    property string searchQuery: ""
    property bool expandedHeight: false
    property bool creatorOpen: false
    property string creatorName: ""
    property string creatorSourcePath: ""
    property string creatorAtmosphere: "none"
    property string creatorSound: "none"
    property var displayWorlds: []

    FileDialog {
        id: mediaPicker
        title: "Choose a Photo or Video for Your Custom World"
        nameFilters: [
            "Photos & Videos (*.png *.jpg *.jpeg *.webp *.bmp *.mp4 *.webm *.mkv *.mov *.gif)",
            "Photos (*.png *.jpg *.jpeg *.webp *.bmp)",
            "Videos (*.mp4 *.webm *.mkv *.mov *.gif)"
        ]
        onAccepted: {
            sheet.creatorSourcePath = selectedFile.toString()
            if (sheet.creatorName.trim().length === 0) {
                var p = selectedFile.toString()
                var base = p.substring(p.lastIndexOf("/") + 1)
                var dot = base.lastIndexOf(".")
                if (dot > 0) base = base.substring(0, dot)
                sheet.creatorName = decodeURIComponent(base).replace(/[_-]+/g, " ")
            }
        }
    }

    function refreshWorlds() {
        displayWorlds = studio.filteredWorlds(activeMood, searchQuery)
    }

    function focusSearch() {
        searchInput.forceActiveFocus()
    }

    Connections {
        target: studio
        function onCatalogChanged() { sheet.refreshWorlds() }
        function onSettingsChanged() { sheet.refreshWorlds() }
    }

    onActiveMoodChanged: refreshWorlds()
    onSearchQueryChanged: refreshWorlds()
    onIsOpenChanged: {
        if (isOpen) refreshWorlds()
        else {
            expandedHeight = false
            creatorOpen = false
            searchInput.focus = false
        }
    }
    Component.onCompleted: refreshWorlds()

    SpringValue {
        id: openSpring
        target: sheet.isOpen ? 1.0 : 0.0
        stiffness: sheet.isOpen ? 270 : 340
        dampingRatio: sheet.isOpen ? 0.92 : 1.00
    }

    SpringValue {
        id: heightSpring
        target: sheet.expandedHeight ? 1.0 : 0.0
        stiffness: 340
        dampingRatio: 0.90
    }

    readonly property real baseH: Math.min(sceneHeight * 0.72, Math.max(426, sceneHeight * 0.58))
    readonly property real fullH: Math.min(sceneHeight - 86, Math.max(baseH, sceneHeight * 0.82))
    readonly property real targetHeight: baseH + (fullH - baseH) * heightSpring.value
    readonly property real slideOffset: (1.0 - openSpring.value) * (targetHeight + 56)

    width: Math.min(sceneWidth - 36, 1360)
    height: targetHeight
    x: Math.round((sceneWidth - width) * 0.5)
    y: sceneHeight - height - 16 + slideOffset
    opacity: Math.max(0.0, Math.min(1.0, openSpring.value * 1.4))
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
        shadowPad: 52
        tintColor: Qt.rgba(0.063, 0.078, 0.110, 0.62)
        borderColor: Qt.rgba(1.0, 0.97, 0.91, 0.24)
        refractStrength: 5.0
        shadowStrength: 0.92
        reducedTransparency: sheet.reducedTransparency
    }

    HoverHandler {
        onHoveredChanged: sheet.hovered = hovered
    }

    /* Absorb background clicks so clicking inside drawer doesn't dismiss it */
    MouseArea {
        anchors.fill: parent
        onClicked: function(mouse) { mouse.accepted = true }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 20
        anchors.rightMargin: 20
        anchors.topMargin: 10
        anchors.bottomMargin: 16
        spacing: 10

        /* Interactive pull handle — click to expand/collapse between 2-row and full-browse height */
        Item {
            Layout.alignment: Qt.AlignHCenter
            implicitWidth: 96
            implicitHeight: 16

            Rectangle {
                anchors.centerIn: parent
                width: handleMa.containsMouse ? 58 : 44
                height: 4
                radius: 2
                color: Qt.rgba(1.0, 0.97, 0.91, handleMa.containsMouse ? 0.44 : 0.24)
            }

            MouseArea {
                id: handleMa
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: sheet.expandedHeight = !sheet.expandedHeight
            }
        }

        /* Header & Mood Filter Strip + Inline Search */
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Flickable {
                Layout.fillWidth: true
                implicitHeight: 36
                contentWidth: moodRow.implicitWidth
                contentHeight: 36
                clip: true
                flickableDirection: Flickable.HorizontalFlick

                Row {
                    id: moodRow
                    spacing: 6
                    anchors.verticalCenter: parent.verticalCenter

                    Repeater {
                        model: studio.moodCollections
                        delegate: GlassButton {
                            required property var modelData
                            text: modelData.label
                            compact: true
                            subtle: sheet.activeMood !== modelData.id
                            active: sheet.activeMood === modelData.id
                            horizontalPadding: 13
                            onClicked: sheet.activeMood = modelData.id
                        }
                    }
                }
            }

            /* Inline Warm Glass Search Input */
            Rectangle {
                implicitWidth: sheet.width < 840 ? 156 : 212
                implicitHeight: 34
                radius: 17
                color: Qt.rgba(1.0, 0.98, 0.94, searchInput.activeFocus ? 0.11 : 0.06)
                border.width: 1
                border.color: searchInput.activeFocus
                    ? Qt.rgba(0.965, 0.808, 0.569, 0.52)
                    : Qt.rgba(1.0, 0.97, 0.91, 0.16)

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 10
                    spacing: 6

                    DockIcon {
                        iconName: "search"
                        iconSize: 15
                        iconColor: "#D5D7DF"
                        opacity: 0.78
                    }

                    TextInput {
                        id: searchInput
                        Layout.fillWidth: true
                        color: "#FFFBF2"
                        selectionColor: Qt.rgba(0.965, 0.808, 0.569, 0.35)
                        selectedTextColor: "#FFFBF2"
                        font.pixelSize: 13
                        clip: true
                        verticalAlignment: TextInput.AlignVCenter
                        onTextChanged: sheet.searchQuery = text
                        Keys.onEscapePressed: function(event) {
                            if (event.isAutoRepeat) { event.accepted = true; return }
                            if (text.length > 0) {
                                text = ""
                                win.notifyEscUnwind()
                            } else {
                                win.handleEscape(false)
                            }
                            event.accepted = true
                        }

                        Text {
                            anchors.fill: parent
                            verticalAlignment: Text.AlignVCenter
                            text: "Filter worlds…"
                            color: Qt.rgba(0.84, 0.85, 0.88, 0.52)
                            font.pixelSize: 13
                            visible: searchInput.text.length === 0
                            renderType: Text.NativeRendering
                        }
                    }

                    Text {
                        text: "×"
                        color: "#D5D7DF"
                        font.pixelSize: 16
                        visible: searchInput.text.length > 0
                        renderType: Text.NativeRendering
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -4
                            cursorShape: Qt.PointingHandCursor
                            onClicked: searchInput.text = ""
                        }
                    }
                }
            }

            GlassButton {
                text: sheet.creatorOpen ? "Back to Worlds" : "+ Create"
                compact: true
                accent: !sheet.creatorOpen
                subtle: sheet.creatorOpen
                onClicked: sheet.creatorOpen = !sheet.creatorOpen
            }

            GlassButton {
                text: sheet.expandedHeight ? "Compact" : "Expand"
                compact: true
                subtle: true
                visible: sheet.width >= 820 && !sheet.creatorOpen
                onClicked: sheet.expandedHeight = !sheet.expandedHeight
            }

            GlassButton {
                text: "Close"
                compact: true
                subtle: true
                onClicked: studio.closeSheets()
            }
        }

        /* Responsive 4-col (1280+) / 3-col (760+) / 2-col (<760) Grid — 2 full unclipped rows visible! */
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            /* Non-Coder Living Photo & Video World Creator */
            Flickable {
                id: creatorPane
                anchors.fill: parent
                visible: sheet.creatorOpen
                contentWidth: width
                contentHeight: creatorCol.implicitHeight + 16
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                flickDeceleration: 3200
                maximumFlickVelocity: 6000

                SmoothScroll { flickable: creatorPane }

                ColumnLayout {
                    id: creatorCol
                    width: Math.min(parent.width, 860)
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 14

                    Text {
                        text: "Add Your Own Photo or Video"
                        color: "#FFFBF2"
                        font.pixelSize: 20
                        font.weight: Font.DemiBold
                        renderType: Text.NativeRendering
                    }
                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: "Pick any photo or short video to use as a Lull world. Effects and sound are completely optional — leave them on None to keep your image or video exactly as it is."
                        color: Qt.rgba(0.86, 0.87, 0.91, 0.85)
                        font.pixelSize: 13
                        renderType: Text.NativeRendering
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 14

                        /* Preview Tile */
                        Rectangle {
                            Layout.preferredWidth: 240
                            Layout.preferredHeight: 136
                            radius: 14
                            color: Qt.rgba(1.0, 0.98, 0.94, 0.06)
                            border.width: 1
                            border.color: Qt.rgba(1.0, 0.97, 0.91, 0.18)
                            clip: true

                            Image {
                                anchors.fill: parent
                                source: sheet.creatorSourcePath
                                fillMode: Image.PreserveAspectCrop
                                visible: sheet.creatorSourcePath.length > 0 && !/\.(mp4|webm|mkv|mov|m4v)$/i.test(sheet.creatorSourcePath)
                            }
                            Column {
                                anchors.centerIn: parent
                                spacing: 4
                                visible: sheet.creatorSourcePath.length === 0 || /\.(mp4|webm|mkv|mov|m4v)$/i.test(sheet.creatorSourcePath)
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: sheet.creatorSourcePath.length > 0 ? "Video Selected" : "No Media Chosen"
                                    color: "#FFFBF2"
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    renderType: Text.NativeRendering
                                }
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: sheet.creatorSourcePath.length > 0 ? "Video ready" : "Pick a photo or video"
                                    color: Qt.rgba(0.84, 0.85, 0.88, 0.72)
                                    font.pixelSize: 11
                                    renderType: Text.NativeRendering
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            GlassButton {
                                text: sheet.creatorSourcePath.length > 0 ? "Change Photo or Video…" : "Choose Photo or Video…"
                                accent: sheet.creatorSourcePath.length === 0
                                onClicked: mediaPicker.open()
                            }

                            Text {
                                text: "World Name"
                                color: Qt.rgba(0.96, 0.94, 0.90, 0.85)
                                font.pixelSize: 12
                                font.weight: Font.Medium
                                renderType: Text.NativeRendering
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: 38
                                radius: 12
                                color: Qt.rgba(1.0, 0.98, 0.94, 0.08)
                                border.width: 1
                                border.color: nameField.activeFocus
                                    ? Qt.rgba(0.965, 0.808, 0.569, 0.60)
                                    : Qt.rgba(1.0, 0.97, 0.91, 0.18)

                                TextInput {
                                    id: nameField
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    verticalAlignment: TextInput.AlignVCenter
                                    color: "#FFFBF2"
                                    font.pixelSize: 14
                                    text: sheet.creatorName
                                    onTextEdited: sheet.creatorName = text
                                    Text {
                                        anchors.fill: parent
                                        verticalAlignment: Text.AlignVCenter
                                        text: "e.g. Kyoto Rain, Cozy Cabin, Ocean Sunset…"
                                        color: Qt.rgba(0.84, 0.85, 0.88, 0.45)
                                        font.pixelSize: 13
                                        visible: nameField.text.length === 0
                                        renderType: Text.NativeRendering
                                    }
                                }
                            }
                        }
                    }

                    Text {
                        text: "Visual Effect (Optional)"
                        color: Qt.rgba(0.96, 0.94, 0.90, 0.85)
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        renderType: Text.NativeRendering
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        Repeater {
                            model: [
                                { id: "none", label: "None (Original)" },
                                { id: "motion", label: "Gentle Motion" },
                                { id: "rain", label: "Rain" },
                                { id: "snow", label: "Snow" },
                                { id: "dust", label: "Glowing Dust" },
                                { id: "sunbeams", label: "Sunbeams" },
                                { id: "stars", label: "Stars" }
                            ]
                            delegate: GlassButton {
                                required property var modelData
                                text: modelData.label
                                compact: true
                                active: sheet.creatorAtmosphere === modelData.id
                                subtle: sheet.creatorAtmosphere !== modelData.id
                                onClicked: sheet.creatorAtmosphere = modelData.id
                            }
                        }
                    }

                    Text {
                        text: "Background Sound (Optional)"
                        color: Qt.rgba(0.96, 0.94, 0.90, 0.85)
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        renderType: Text.NativeRendering
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        Repeater {
                            model: [
                                { id: "none", label: "None (Silent)" },
                                { id: "orchard_dusk", label: "Acoustic Guitar" },
                                { id: "window_rain", label: "Felt Piano & Rain" },
                                { id: "vinyl_jazz", label: "Late-Night Jazz" },
                                { id: "zen_ink", label: "Japanese Koto" },
                                { id: "hearth_alcove", label: "Folk Guitar & Hearth" },
                                { id: "deep_swell", label: "Cello & Ocean" },
                                { id: "reef_flow", label: "Kalimba" },
                                { id: "stratos_air", label: "Harp & Clouds" }
                            ]
                            delegate: GlassButton {
                                required property var modelData
                                text: modelData.label
                                compact: true
                                active: sheet.creatorSound === modelData.id
                                subtle: sheet.creatorSound !== modelData.id
                                onClicked: {
                                    sheet.creatorSound = modelData.id
                                    studio.previewSoundPreset(modelData.id)
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Item { Layout.fillWidth: true }
                        GlassButton {
                            text: "Cancel"
                            subtle: true
                            onClicked: {
                                sheet.creatorOpen = false
                                studio.setSetting("sound_enabled", Boolean(studio.settings.sound_enabled))
                            }
                        }
                        GlassButton {
                            text: "Create World"
                            accent: true
                            enabled: sheet.creatorSourcePath.length > 0
                            onClicked: {
                                var res = studio.createCustomWorld(
                                    sheet.creatorName,
                                    sheet.creatorSourcePath,
                                    sheet.creatorAtmosphere,
                                    sheet.creatorSound
                                )
                                if (res && res.ok) {
                                    sheet.creatorName = ""
                                    sheet.creatorSourcePath = ""
                                    sheet.creatorAtmosphere = "none"
                                    sheet.creatorSound = "none"
                                    sheet.creatorOpen = false
                                    studio.closeSheets()
                                }
                            }
                        }
                    }
                }
            }

            GridView {
                id: worldGrid
                anchors.fill: parent
                anchors.leftMargin: -7
                anchors.rightMargin: -7
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                flickDeceleration: 3200
                maximumFlickVelocity: 6000
                visible: !sheet.creatorOpen && sheet.displayWorlds.length > 0

                SmoothScroll { flickable: worldGrid; stepPx: 135 }

                readonly property int cols: width >= 980 ? 4 : (width >= 680 ? 3 : 2)
                cellWidth: Math.floor(width / cols)
                cellHeight: 162
                model: sheet.displayWorlds

                delegate: Item {
                    id: cardWrap
                    width: worldGrid.cellWidth
                    height: worldGrid.cellHeight

                    required property var modelData
                    required property int index
                    readonly property bool isActive: modelData.id === studio.activeWorldId
                    readonly property bool isFav: {
                        var favs = studio.settings.favorites || []
                        return favs.indexOf(modelData.id) >= 0
                    }
                    readonly property int colIndex: index % worldGrid.cols

                    SpringValue {
                        id: cardHoverSpring
                        target: cardMa.pressed ? 0.45 : ((cardMa.containsMouse || delMa.containsMouse) ? 1.0 : 0.0)
                        stiffness: 520
                        dampingRatio: 0.82
                    }

                    SpringValue {
                        id: cardPressSpring
                        target: cardMa.pressed ? 0.97 : 1.0
                        stiffness: 700
                        dampingRatio: 0.76
                    }

                    readonly property real staggerProgress: Math.max(0.0, Math.min(1.0, (openSpring.value - colIndex * 0.045) / 0.72))

                    Item {
                        id: cardFrame
                        anchors.fill: parent
                        anchors.margins: 7
                        opacity: cardWrap.staggerProgress
                        scale: cardPressSpring.value
                        transform: Translate {
                            y: (1.0 - cardWrap.staggerProgress) * 10 - cardHoverSpring.value * 3.0
                        }

                        /* Anti-aliased 16 px SDF rounded corner mask */
                        Item {
                            id: cardClipLayer
                            anchors.fill: parent
                            layer.enabled: true
                            layer.smooth: true
                            layer.effect: ShaderEffect {
                                property size u_Size: Qt.size(cardClipLayer.width, cardClipLayer.height)
                                property real u_Radius: 16.0
                                fragmentShader: shaderDirUrl + "/rounded_card.frag.qsb"
                            }

                            Rectangle {
                                anchors.fill: parent
                                color: "#141821"
                            }

                            Image {
                                anchors.fill: parent
                                source: cardWrap.modelData.thumbUrl || ""
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                smooth: true
                                mipmap: true
                                scale: 1.0 + 0.038 * cardHoverSpring.value
                            }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                height: 74
                                gradient: Gradient {
                                    GradientStop { position: 0.0; color: Qt.rgba(0.04, 0.05, 0.07, 0.0) }
                                    GradientStop { position: 0.55; color: Qt.rgba(0.04, 0.05, 0.07, 0.74) }
                                    GradientStop { position: 1.0; color: Qt.rgba(0.04, 0.05, 0.07, 0.95) }
                                }
                            }

                            Column {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                anchors.leftMargin: 14
                                anchors.rightMargin: 14
                                anchors.bottomMargin: 11
                                spacing: 2

                                Text {
                                    text: cardWrap.modelData.name
                                    color: "#FFFBF2"
                                    font.pixelSize: 16
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                    width: parent.width
                                    renderType: Text.NativeRendering
                                }
                                Text {
                                    text: cardWrap.modelData.subtitle
                                    color: Qt.rgba(0.86, 0.87, 0.91, 0.88)
                                    font.pixelSize: 13
                                    elide: Text.ElideRight
                                    width: parent.width
                                    renderType: Text.NativeRendering
                                }
                            }
                        }

                        /* Crisp warm champagne active rim */
                        Rectangle {
                            anchors.fill: parent
                            radius: 16
                            color: "transparent"
                            border.width: cardWrap.isActive ? 2 : 1
                            border.color: cardWrap.isActive
                                ? "#F6CE91"
                                : Qt.rgba(1.0, 0.97, 0.91, 0.16 + 0.24 * cardHoverSpring.value)
                        }

                        MouseArea {
                            id: cardMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: studio.selectWorld(cardWrap.modelData.id, false)
                            onDoubleClicked: studio.selectWorld(cardWrap.modelData.id, true)
                        }

                        /* Compute requirement badge when running on OpenGL 3.3-4.2 GPUs */
                        Rectangle {
                            visible: !studio.hasCompute && Boolean(cardWrap.modelData.has_compute)
                            anchors.top: parent.top
                            anchors.left: parent.left
                            anchors.topMargin: 8
                            anchors.leftMargin: 8
                            implicitWidth: glReqLbl.implicitWidth + 12
                            implicitHeight: 20
                            radius: 10
                            color: Qt.rgba(0.055, 0.068, 0.098, 0.84)
                            border.width: 1
                            border.color: Qt.rgba(0.965, 0.808, 0.569, 0.45)
                            Text {
                                id: glReqLbl
                                anchors.centerIn: parent
                                text: "GL 4.3+"
                                color: "#F6CE91"
                                font.family: "JetBrains Mono, monospace"
                                font.pixelSize: 10
                                font.weight: Font.Bold
                                renderType: Text.NativeRendering
                            }
                        }

                        /* Custom world badge + discrete delete button on hover */
                        Rectangle {
                            visible: Boolean(cardWrap.modelData.isCustom)
                            anchors.top: parent.top
                            anchors.left: parent.left
                            anchors.topMargin: 8
                            anchors.leftMargin: 8
                            implicitWidth: customLbl.implicitWidth + 12
                            implicitHeight: 20
                            radius: 10
                            color: Qt.rgba(0.055, 0.068, 0.098, 0.84)
                            border.width: 1
                            border.color: Qt.rgba(0.965, 0.808, 0.569, 0.45)
                            Text {
                                id: customLbl
                                anchors.centerIn: parent
                                text: "Custom"
                                color: "#F6CE91"
                                font.pixelSize: 10
                                font.weight: Font.DemiBold
                                renderType: Text.NativeRendering
                            }
                        }

                        Rectangle {
                            visible: Boolean(cardWrap.modelData.isCustom)
                            z: 10
                            anchors.top: parent.top
                            anchors.right: parent.right
                            anchors.topMargin: 8
                            anchors.rightMargin: 42
                            width: 28
                            height: 28
                            radius: 14
                            opacity: (delMa.containsMouse || cardHoverSpring.value > 0.05) ? 1.0 : 0.78
                            color: delMa.containsMouse ? Qt.rgba(0.78, 0.22, 0.22, 0.92) : Qt.rgba(0.06, 0.07, 0.10, 0.82)
                            border.width: 1
                            border.color: delMa.containsMouse ? Qt.rgba(1.0, 0.75, 0.75, 0.65) : Qt.rgba(1.0, 0.97, 0.91, 0.24)
                            Text {
                                anchors.centerIn: parent
                                text: "×"
                                color: "#FFFBF2"
                                font.pixelSize: 16
                                renderType: Text.NativeRendering
                            }
                            MouseArea {
                                id: delMa
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: function(mouse) {
                                    mouse.accepted = true
                                    studio.deleteCustomWorld(cardWrap.modelData.id)
                                }
                            }
                        }

                        /* Discrete top-right tactile favorite star */
                        GlassStarButton {
                            anchors.top: parent.top
                            anchors.right: parent.right
                            anchors.topMargin: 8
                            anchors.rightMargin: 8
                            buttonSize: 28
                            starred: cardWrap.isFav
                            opacity: (cardWrap.isFav || cardHoverSpring.value > 0.05) ? 1.0 : 0.72
                            onClicked: studio.toggleFavorite(cardWrap.modelData.id)
                        }
                    }
                }
            }

            /* Actionable Empty State */
            Column {
                anchors.centerIn: parent
                spacing: 10
                visible: !sheet.creatorOpen && sheet.displayWorlds.length === 0

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: (sheet.activeMood === "favorites" && sheet.searchQuery.length === 0)
                        ? "No favorite worlds yet"
                        : "No worlds match your filter"
                    color: "#FFFBF2"
                    font.pixelSize: 17
                    font.weight: Font.DemiBold
                    renderType: Text.NativeRendering
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: (sheet.activeMood === "favorites" && sheet.searchQuery.length === 0)
                        ? "Star any world to build your personal rotation."
                        : "Try a different keyword or browse curated scenes."
                    color: "#D5D7DF"
                    font.pixelSize: 13
                    renderType: Text.NativeRendering
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 10

                    GlassButton {
                        text: "Star Current World"
                        accent: true
                        visible: sheet.activeMood === "favorites" && sheet.searchQuery.length === 0
                        onClicked: studio.toggleFavorite(studio.activeWorldId)
                    }
                    GlassButton {
                        text: sheet.searchQuery.length > 0 ? "Clear Filter" : "Browse Curated"
                        subtle: true
                        onClicked: {
                            searchInput.text = ""
                            sheet.activeMood = "curated"
                        }
                    }
                }
            }
        }
    }
}
