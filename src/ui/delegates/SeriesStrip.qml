// SPDX-License-Identifier: MIT
// SeriesStrip(series?): a thumbnail per series, from the listSeries query. Clicking shows the
// series from its middle image.
import QtQuick
import QtQuick.Controls
import BurnTheReport

Rectangle {
    id: root
    property var node
    property var props
    property var ui
    color: Look.panel
    implicitHeight: 96
    readonly property var series: Array.isArray(props.series) && props.series.length ? props.series : App.seriesList

    ListView {
        id: list
        anchors.fill: parent
        anchors.margins: 8
        orientation: ListView.Horizontal
        spacing: 8
        clip: true
        model: root.series
        delegate: Rectangle {
            id: tile
            required property var modelData
            readonly property int number: modelData.series
            readonly property bool current: App.series === number
            readonly property int index: App.slices.seriesIndexOf(number)
            readonly property int middle: index >= 0 ? App.slices.imageNumberAt(index, Math.floor(App.slices.imageCount(index) / 2)) : 0
            width: 220
            height: ListView.view.height
            radius: Look.radiusSmall
            color: current ? Look.active : hover.containsMouse ? Look.raisedHover : Look.raised
            border.width: current ? 1.5 : 1
            border.color: current ? Look.accent : Look.border
            Image {
                id: thumb
                x: 6; y: 6
                width: height; height: parent.height - 12
                asynchronous: true
                cache: true
                fillMode: Image.PreserveAspectFit
                sourceSize: Qt.size(128, 128)
                source: tile.index >= 0 ? "image://slice/" + tile.number + "/" + tile.middle + "/" + App.resolveWindow(App.window).width + "/" + App.resolveWindow(App.window).level : ""
                Rectangle { anchors.fill: parent; color: "transparent"; border.width: 1; border.color: Look.border }
            }
            Column {
                anchors { left: thumb.right; leftMargin: 10; right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                spacing: 3
                Text { text: qsTr("Se %1").arg(tile.number); color: Look.text; font.pixelSize: Look.fontTitle; font.weight: Font.DemiBold; font.family: Look.mono }
                Text { width: parent.width; text: tile.modelData.description ?? ""; color: Look.textSecondary; font.pixelSize: Look.fontSmall; elide: Text.ElideRight }
                Text { text: qsTr("%n images", "", tile.modelData.images ?? 0); color: Look.textTertiary; font.pixelSize: Look.fontSmall }
            }
            MouseArea {
                id: hover
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    App.setState("$series", tile.number)
                    App.setState("$image", tile.middle)
                }
            }
        }
    }
}
