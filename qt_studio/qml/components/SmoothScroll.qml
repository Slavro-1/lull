import QtQuick

/* Responsive smooth wheel scrolling for Flickable, ListView, and GridView. */
Item {
    id: root

    required property Flickable flickable
    property real stepPx: 115
    property int animDuration: 120
    property real targetY: 0

    anchors.fill: parent

    function maxScrollY() {
        if (!flickable) return 0
        return Math.max(0, flickable.contentHeight - flickable.height)
    }

    NumberAnimation {
        id: scrollAnim
        target: root.flickable
        property: "contentY"
        duration: root.animDuration
        easing.type: Easing.OutCubic
    }

    WheelHandler {
        target: null
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        orientation: Qt.Vertical

        onWheel: function(event) {
            if (!root.flickable) return
            var maxY = root.maxScrollY()
            if (maxY <= 0) return

            // High-precision touchpad: apply pixelDelta directly for instant tracking.
            if (event.pixelDelta && event.pixelDelta.y !== 0) {
                scrollAnim.stop()
                var nextDirect = Math.max(0, Math.min(maxY, root.flickable.contentY - event.pixelDelta.y * 1.15))
                root.flickable.contentY = nextDirect
                root.targetY = nextDirect
                event.accepted = true
                return
            }

            // Discrete mouse wheel: crisp step with momentum accumulation.
            var notches = event.angleDelta.y / 120.0
            if (notches === 0) return
            var base = scrollAnim.running ? root.targetY : root.flickable.contentY
            root.targetY = Math.max(0, Math.min(maxY, base - notches * root.stepPx))
            scrollAnim.stop()
            scrollAnim.from = root.flickable.contentY
            scrollAnim.to = root.targetY
            scrollAnim.start()
            event.accepted = true
        }
    }

    Connections {
        target: root.flickable
        function onDraggingChanged() {
            if (root.flickable && root.flickable.dragging) {
                scrollAnim.stop()
                root.targetY = root.flickable.contentY
            }
        }
    }
}
