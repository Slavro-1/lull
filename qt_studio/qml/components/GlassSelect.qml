import QtQuick
import LullStudio 1.0

/* In-canvas bespoke pill selector with smooth expanding option list (zero ugly OS dropdowns). */
Item {
    id: sel

    /* Array of { id: ..., label: "..." } */
    property var options: []
    property var currentValue: ""
    property bool expanded: false
    signal selected(var value)

    readonly property string currentLabel: {
        for (var i = 0; i < options.length; ++i) {
            if (options[i].id === currentValue) return options[i].label
        }
        return options.length > 0 ? options[0].label : ""
    }

    implicitWidth: 210
    implicitHeight: 36 + expandSpring.value * (optionsCol.implicitHeight + 10)

    SpringValue {
        id: expandSpring
        target: sel.expanded ? 1.0 : 0.0
        stiffness: 520
        dampingRatio: 0.90
    }

    Column {
        anchors.fill: parent
        spacing: 6

        /* Trigger pill */
        Rectangle {
            width: parent.width
            height: 36
            radius: 18
            color: sel.expanded
                ? Qt.rgba(0.965, 0.808, 0.569, 0.16)
                : Qt.rgba(1.0, 0.98, 0.94, trigMa.containsMouse ? 0.12 : 0.07)
            border.width: 1
            border.color: sel.expanded
                ? Qt.rgba(0.965, 0.808, 0.569, 0.45)
                : Qt.rgba(1.0, 0.97, 0.91, 0.16)

            Text {
                anchors.left: parent.left
                anchors.right: chev.left
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: 14
                anchors.rightMargin: 8
                text: sel.currentLabel
                color: sel.expanded ? "#F6CE91" : "#FFFBF2"
                font.pixelSize: 13
                font.weight: Font.Medium
                elide: Text.ElideRight
                renderType: Text.NativeRendering
            }

            Text {
                id: chev
                anchors.right: parent.right
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                text: "▾"
                color: "#D5D7DF"
                font.pixelSize: 13
                rotation: expandSpring.value * 180
                renderType: Text.NativeRendering
            }

            MouseArea {
                id: trigMa
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: sel.expanded = !sel.expanded
            }
        }

        /* Smoothly revealed inline option list */
        Rectangle {
            width: parent.width
            height: Math.max(0, expandSpring.value * (optionsCol.implicitHeight + 10))
            visible: expandSpring.value > 0.02
            clip: true
            radius: 14
            color: Qt.rgba(0.055, 0.068, 0.098, 0.88)
            border.width: 1
            border.color: Qt.rgba(1.0, 0.97, 0.91, 0.16)

            Column {
                id: optionsCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 5
                spacing: 2

                Repeater {
                    model: sel.options
                    delegate: Rectangle {
                        required property var modelData
                        width: optionsCol.width
                        height: 30
                        radius: 9
                        readonly property bool isCur: modelData.id === sel.currentValue
                        color: isCur
                            ? Qt.rgba(0.965, 0.808, 0.569, 0.20)
                            : (optMa.containsMouse ? Qt.rgba(1.0, 0.98, 0.94, 0.09) : "transparent")

                        Text {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            text: modelData.label
                            color: isCur ? "#F6CE91" : "#FFFBF2"
                            font.pixelSize: 13
                            font.weight: isCur ? Font.DemiBold : Font.Normal
                            elide: Text.ElideRight
                            renderType: Text.NativeRendering
                        }

                        MouseArea {
                            id: optMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                sel.expanded = false
                                sel.selected(modelData.id)
                            }
                        }
                    }
                }
            }
        }
    }
}
