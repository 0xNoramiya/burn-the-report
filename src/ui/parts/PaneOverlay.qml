// SPDX-License-Identifier: MIT
// What a pane prints over the image: "Se 3 · Im 45" exactly as reports cite images, the window,
// orientation letters on each edge, the value under the pointer, and the ruler.
import QtQuick
import QtQuick.Shapes
import BurnTheReport

Item {
    id: overlay
    property var pane
    property string windowName: ""
    property real windowWidth: 0
    property real windowLevel: 0
    property bool showFrame: false
    // A sibling laid over its pane, not a child of it: the Repeater that makes it keeps the order
    // of its own items.
    x: pane ? pane.x : 0
    y: pane ? pane.y : 0
    width: pane ? pane.width : 0
    height: pane ? pane.height : 0
    z: 1
    visible: pane !== null && pane.seriesNumber > 0

    component Label: Text {
        color: Look.overlayText
        font.pixelSize: Look.fontBody
        style: Text.Outline
        styleColor: "#000000"
    }

    Rectangle {
        anchors.fill: parent
        color: "transparent"
        border.width: overlay.showFrame ? 1 : 0
        border.color: overlay.pane && overlay.pane.active ? Look.accent : "#2A2F36"
    }

    Column {
        x: 12; y: 10
        spacing: 2
        Label {
            objectName: "seImLabel"
            text: overlay.pane ? qsTr("Se %1 · Im %2").arg(overlay.pane.seriesNumber).arg(overlay.pane.imageNumber) : ""
            font.pixelSize: Look.fontHeading
            font.weight: Font.DemiBold
            font.family: Look.mono
        }
        Label {
            text: overlay.pane ? qsTr("%1 of %2").arg(overlay.pane.imageNumber).arg(overlay.pane.imageCount) + "  " + overlay.pane.seriesDescription : ""
            color: "#B4BBC4"
            font.pixelSize: Look.fontSmall
        }
    }
    Column {
        anchors { right: parent.right; top: parent.top; rightMargin: 12; topMargin: 10 }
        spacing: 2
        Label {
            anchors.right: parent.right
            text: (overlay.windowName !== "" ? overlay.windowName + "  " : "") + "W " + Math.round(overlay.windowWidth) + " L " + Math.round(overlay.windowLevel)
            font.family: Look.mono
            font.pixelSize: Look.fontSmall + 1
        }
        Label {
            anchors.right: parent.right
            visible: overlay.pane && Math.abs(overlay.pane.zoom - 1) > 0.01
            text: overlay.pane ? overlay.pane.zoom.toFixed(1) + "×" : ""
            color: "#B4BBC4"
            font.pixelSize: Look.fontSmall
        }
    }
    Label {
        anchors { left: parent.left; bottom: parent.bottom; leftMargin: 12; bottomMargin: 10 }
        visible: overlay.pane && overlay.pane.pointerInside
        text: overlay.pane ? Math.round(overlay.pane.pointerValue) + (overlay.pane.unit !== "" ? " " + overlay.pane.unit : "") : ""
        font.family: Look.mono
        font.pixelSize: Look.fontSmall + 1
    }
    Label {
        anchors { right: parent.right; bottom: parent.bottom; rightMargin: 12; bottomMargin: 10 }
        visible: overlay.pane && overlay.pane.loading
        text: qsTr("Loading")
        color: "#B4BBC4"
        font.pixelSize: Look.fontSmall
    }

    // Orientation letters
    Label { anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 8 } text: overlay.pane ? overlay.pane.labelTop : ""; font.weight: Font.Bold }
    Label { anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 8 } text: overlay.pane ? overlay.pane.labelBottom : ""; font.weight: Font.Bold }
    Label { anchors { verticalCenter: parent.verticalCenter; left: parent.left; leftMargin: 10 } text: overlay.pane ? overlay.pane.labelLeft : ""; font.weight: Font.Bold }
    Label { anchors { verticalCenter: parent.verticalCenter; right: parent.right; rightMargin: 10 } text: overlay.pane ? overlay.pane.labelRight : ""; font.weight: Font.Bold }

    // The ruler: shift-drag on the image.
    Item {
        id: ruler
        anchors.fill: parent
        visible: overlay.pane && overlay.pane.hasRuler
        // Re-evaluated when the view or the ruler moves.
        readonly property int tick: overlay.pane ? (overlay.pane.zoom * 1000 + overlay.pane.pan.x * 7 + overlay.pane.pan.y * 13 + overlay.width + overlay.height) : 0
        readonly property point a: overlay.pane && visible ? (tick, overlay.pane.imageToItem(overlay.pane.rulerFrom)) : Qt.point(0, 0)
        readonly property point b: overlay.pane && visible ? (tick, overlay.pane.imageToItem(overlay.pane.rulerTo)) : Qt.point(0, 0)
        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: "#FFD166"
                strokeWidth: 1.5
                fillColor: "transparent"
                startX: ruler.a.x; startY: ruler.a.y
                PathLine { x: ruler.b.x; y: ruler.b.y }
            }
        }
        Rectangle { x: ruler.a.x - 3; y: ruler.a.y - 3; width: 6; height: 6; radius: 3; color: "#FFD166" }
        Rectangle { x: ruler.b.x - 3; y: ruler.b.y - 3; width: 6; height: 6; radius: 3; color: "#FFD166" }
        Label {
            x: (ruler.a.x + ruler.b.x) / 2 + 8
            y: (ruler.a.y + ruler.b.y) / 2 - height - 4
            text: overlay.pane ? (overlay.pane.hasSpacing ? overlay.pane.rulerMm.toFixed(1) + " mm" : qsTr("no pixel spacing")) : ""
            color: "#FFD166"
            font.family: Look.mono
            font.weight: Font.DemiBold
        }
    }
}
