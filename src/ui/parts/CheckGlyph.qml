// SPDX-License-Identifier: MIT
// A drawn check mark (the bundled fonts have no U+2713).
import QtQuick
import QtQuick.Shapes

Shape {
    id: glyph
    property color color: "white"
    property real stroke: 1.8
    implicitWidth: 12
    implicitHeight: 12
    preferredRendererType: Shape.CurveRenderer
    ShapePath {
        strokeColor: glyph.color
        strokeWidth: glyph.stroke
        fillColor: "transparent"
        capStyle: ShapePath.RoundCap
        joinStyle: ShapePath.RoundJoin
        startX: glyph.width * 0.12; startY: glyph.height * 0.55
        PathLine { x: glyph.width * 0.4; y: glyph.height * 0.82 }
        PathLine { x: glyph.width * 0.9; y: glyph.height * 0.2 }
    }
}
