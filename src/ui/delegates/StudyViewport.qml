// SPDX-License-Identifier: MIT
// StudyViewport(series, image, window, layout?): the C++ viewer, two-way bound. Scrolling, window
// drags and keys arrive as requests and go to the $variables; the $variables move the viewer.
import QtQuick
import BurnTheReport
import BurnTheReport.Viewer as V

// The C++ item is qualified: this file has the component's name.
V.StudyViewport {
    id: viewport
    objectName: "studyViewport"
    property var node
    property var props
    property var ui
    readonly property var seriesField: ui ? ui.stateField("series", props.series) : null
    readonly property var imageField: ui ? ui.stateField("image", props.image) : null
    readonly property var windowField: ui ? ui.stateField("window", props.window) : null
    readonly property var layoutField: ui ? ui.stateField("layout", props.layout) : null
    readonly property var win: App.resolveWindow(windowField ? windowField.value : "Brain")

    function num(v, fallback) { return typeof v === "number" && isFinite(v) ? v : fallback }

    source: App.slices
    series: num(seriesField ? seriesField.value : undefined, 0)
    image: num(imageField ? imageField.value : undefined, 1)
    windowWidth: win.width
    windowLevel: win.level
    layout: layoutField && typeof layoutField.value === "string" ? layoutField.value : "1x1"
    implicitWidth: 640
    implicitHeight: 480

    onImageRequested: number => { if (imageField) imageField.setValue(number) }
    onSeriesRequested: number => { if (seriesField) seriesField.setValue(number) }
    onWindowRequested: (w, l) => { if (windowField) windowField.setValue({ w: w, l: l }) }

    Rectangle { anchors.fill: parent; color: Look.viewerBg; z: -1 }

    Repeater {
        model: viewport.panes
        delegate: PaneOverlay {
            required property var modelData
            pane: modelData
            windowName: viewport.win.name
            windowWidth: viewport.windowWidth
            windowLevel: viewport.windowLevel
            showFrame: viewport.panes.length > 1
        }
    }

    Column {
        anchors.centerIn: parent
        spacing: 10
        visible: !App.hasStudy
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("No images yet")
            color: Look.overlayText
            font.pixelSize: Look.fontHeading
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Insert a CD or open a folder")
            color: "#9AA2AC"
            font.pixelSize: Look.fontBody
        }
    }
}
