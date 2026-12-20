import QtQuick
import LullStudio 1.0

/* Tactile 144 Hz analytical-spring button:
   hover lift (1.015x), immediate press compression (0.965x), crisp champagne spring release. */
Item {
    id: btn

    property string text: ""
    property string iconName: ""
    property int iconSize: 17
    property bool active: false
    property bool accent: false
    property bool subtle: false
    property bool destructive: false
    property bool compact: false
    property int horizontalPadding: compact ? 12 : 16
    property int buttonHeight: compact ? 34 : 38
    property int fontSize: compact ? 13 : 14
    property string tooltipText: ""
    property string tooltipShortcut: ""
    readonly property bool hovered: ma.containsMouse

    signal clicked()

    readonly property bool iconOnly: iconName.length > 0 && text.length === 0
    implicitWidth: iconOnly
        ? buttonHeight
        : Math.max(compact ? 34 : 44, contentRow.implicitWidth + horizontalPadding * 2)
    implicitHeight: buttonHeight

    SpringValue {
        id: pressSpring
        target: ma.pressed ? 0.965 : (ma.containsMouse ? 1.016 : 1.0)
        stiffness: 700
        dampingRatio: 0.76
    }

    SpringValue {
        id: hoverSpring
        target: ma.pressed ? 0.55 : (ma.containsMouse ? 1.0 : 0.0)
        stiffness: 520
        dampingRatio: 0.84
    }

    Rectangle {
        anchors.fill: parent
        radius: height * 0.5
        scale: pressSpring.value
        color: btn.destructive
            ? Qt.rgba(0.84, 0.28, 0.28, 0.20 + 0.14 * hoverSpring.value)
            : btn.accent
                ? Qt.rgba(0.965, 0.808, 0.569, 0.24 + 0.12 * hoverSpring.value)
                : btn.active
                    ? Qt.rgba(0.965, 0.808, 0.569, 0.16 + 0.08 * hoverSpring.value)
                    : btn.subtle
                        ? Qt.rgba(1.0, 0.98, 0.94, 0.05 + 0.08 * hoverSpring.value)
                        : Qt.rgba(1.0, 0.98, 0.94, 0.08 * hoverSpring.value)
        border.width: (btn.accent || btn.destructive || btn.subtle || hoverSpring.value > 0.05) ? 1 : 0
        border.color: btn.destructive
            ? Qt.rgba(0.96, 0.44, 0.44, 0.44 + 0.24 * hoverSpring.value)
            : btn.accent
                ? Qt.rgba(0.965, 0.808, 0.569, 0.48 + 0.20 * hoverSpring.value)
                : btn.active
                    ? Qt.rgba(0.965, 0.808, 0.569, 0.34)
                    : Qt.rgba(1.0, 0.97, 0.91, (btn.subtle ? 0.12 : 0.0) + 0.18 * hoverSpring.value)

        Row {
            id: contentRow
            anchors.centerIn: parent
            spacing: 7

            DockIcon {
                anchors.verticalCenter: parent.verticalCenter
                visible: btn.iconName.length > 0
                iconName: btn.iconName
                iconSize: btn.iconSize
                iconColor: btn.destructive
                    ? "#FFB4B4"
                    : (btn.active || btn.accent) ? "#F6CE91" : "#FFFBF2"
                opacity: (btn.active || btn.accent || btn.destructive) ? 1.0 : (0.86 + 0.14 * hoverSpring.value)
            }

            Text {
                id: lbl
                anchors.verticalCenter: parent.verticalCenter
                visible: btn.text.length > 0
                text: btn.text
                color: btn.destructive
                    ? "#FFB4B4"
                    : (btn.active || btn.accent) ? "#F6CE91" : "#FFFBF2"
                opacity: (btn.active || btn.accent || btn.destructive) ? 1.0 : (0.86 + 0.14 * hoverSpring.value)
                font.pixelSize: btn.fontSize
                font.weight: (btn.active || btn.accent) ? Font.DemiBold : Font.Medium
                renderType: Text.NativeRendering
            }
        }
    }

    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: btn.clicked()
    }
}
