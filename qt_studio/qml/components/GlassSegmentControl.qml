import QtQuick
import LullStudio 1.0

/* Multi-option segmented pill with ONE persistent gliding champagne glass capsule. */
Item {
    id: seg

    /* Array of { id: "...", label: "..." } */
    property var options: []
    property var currentValue: ""
    property int controlHeight: 36
    property int fontSize: 13
    signal selected(var value)

    implicitHeight: controlHeight
    implicitWidth: 260

    readonly property int currentIndex: {
        for (var i = 0; i < options.length; ++i) {
            if (options[i].id === currentValue) return i
        }
        return 0
    }

    readonly property real cellWidth: options.length > 0 ? Math.max(24, (width - 6) / options.length) : width

    SpringValue {
        id: pillXSpring
        stiffness: 560
        dampingRatio: 0.84
    }

    onCurrentIndexChanged: pillXSpring.target = 3 + currentIndex * cellWidth
    onWidthChanged: pillXSpring.snapTo(3 + currentIndex * cellWidth)
    Component.onCompleted: pillXSpring.snapTo(3 + currentIndex * cellWidth)

    Rectangle {
        anchors.fill: parent
        radius: height * 0.5
        color: Qt.rgba(1.0, 0.98, 0.94, 0.06)
        border.width: 1
        border.color: Qt.rgba(1.0, 0.97, 0.91, 0.14)

        /* Persistent gliding champagne glass capsule */
        Rectangle {
            x: pillXSpring.value
            y: 3
            width: Math.max(20, seg.cellWidth)
            height: parent.height - 6
            radius: height * 0.5
            color: Qt.rgba(0.965, 0.808, 0.569, 0.22)
            border.width: 1
            border.color: Qt.rgba(0.965, 0.808, 0.569, 0.46)
        }

        Row {
            anchors.fill: parent
            anchors.margins: 3

            Repeater {
                model: seg.options
                delegate: Item {
                    required property var modelData
                    required property int index
                    width: seg.cellWidth
                    height: parent.height

                    readonly property bool isCur: index === seg.currentIndex

                    Text {
                        anchors.centerIn: parent
                        text: modelData.label
                        color: isCur ? "#F6CE91" : (segMa.containsMouse ? "#FFFBF2" : "#D5D7DF")
                        font.pixelSize: seg.fontSize
                        font.weight: isCur ? Font.DemiBold : Font.Medium
                        renderType: Text.NativeRendering
                    }

                    MouseArea {
                        id: segMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: seg.selected(modelData.id)
                    }
                }
            }
        }
    }
}
