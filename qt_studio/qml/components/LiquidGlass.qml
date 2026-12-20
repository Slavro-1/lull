import QtQuick

/* Reusable Warm Optical Liquid Glass surface driven by the shared 2-stage Kawase blur pyramid.
   Renders in the exact same Qt Quick scene-graph pass as QML springs — zero 1-frame lag. */
Item {
    id: root

    required property var blurSource
    required property var sharpSource
    required property real sceneWidth
    required property real sceneHeight

    property real originX: 0
    property real originY: 0
    property real glassRadius: 24
    property real shadowPad: 18
    property color tintColor: Qt.rgba(0.063, 0.078, 0.110, 0.56)
    property color borderColor: Qt.rgba(1.0, 0.97, 0.91, 0.24)
    property real refractStrength: 4.5
    property real shadowStrength: 0.85
    property real pressGlow: 0.0
    property bool reducedTransparency: false

    ShaderEffect {
        x: -root.shadowPad
        y: -root.shadowPad
        width: root.width + root.shadowPad * 2
        height: root.height + root.shadowPad * 2

        property var u_BlurTex: root.blurSource
        property var u_SharpTex: root.sharpSource
        property size u_Size: Qt.size(width, height)
        property size u_SceneSize: Qt.size(Math.max(1, root.sceneWidth), Math.max(1, root.sceneHeight))
        property point u_Origin: Qt.point(root.originX - root.shadowPad, root.originY - root.shadowPad)
        property real u_Pad: root.shadowPad
        property real u_Radius: root.glassRadius
        property color u_Tint: root.tintColor
        property color u_BorderColor: root.borderColor
        property real u_Refract: root.refractStrength
        property real u_Shadow: root.shadowStrength
        property real u_PressGlow: root.pressGlow
        property real u_ReducedTrans: root.reducedTransparency ? 1.0 : 0.0

        fragmentShader: shaderDirUrl + "/liquid_glass.frag.qsb"
    }
}
