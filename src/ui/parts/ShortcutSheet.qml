// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BurnTheReport

Sheet {
    id: sheet
    title: qsTr("Keyboard")
    width: Math.min(parent ? parent.width - 80 : 620, 620)
    height: Math.min(parent ? parent.height - 80 : 640, 640)
    readonly property var keys: [
        ["J / K", qsTr("Next / previous finding")],
        ["↑ / ↓", qsTr("Previous / next image")],
        ["W", qsTr("Next window preset (Shift+W: previous)")],
        ["1  2  3  4", qsTr("Layout: 1x1, 1x2, 2x1, 2x2")],
        ["/", qsTr("Ask about the report")],
        ["R", qsTr("Show or hide the report pane")],
        ["P", qsTr("Patient view on or off")],
        ["E", qsTr("Export the PDF")],
        ["?", qsTr("This sheet")],
        [qsTr("Drag"), qsTr("Window: left/right width, up/down level")],
        [qsTr("Wheel"), qsTr("Scroll images; Ctrl+wheel zooms")],
        [qsTr("Middle drag"), qsTr("Pan; double-click resets")],
        [qsTr("Shift+drag"), qsTr("Measure a distance")]
    ]
    // The window's shortcuts are blocked while a sheet is open, so the key that opened this one
    // closes it from inside. A key handler, not a second Shortcut on the same keys: two would be
    // ambiguous to the shortcut map.
    Item {
        focus: true
        Keys.onPressed: event => {
            if (event.text === "?" || event.key === Qt.Key_F1) {
                Ui.shortcutsOpen = false
                event.accepted = true
            }
        }
    }
    GridLayout {
        anchors.fill: parent
        columns: 2
        rowSpacing: 9
        columnSpacing: 22
        Repeater {
            model: sheet.keys.length * 2
            delegate: Text {
                required property int index
                readonly property var entry: sheet.keys[Math.floor(index / 2)]
                text: index % 2 === 0 ? entry[0] : entry[1]
                color: index % 2 === 0 ? Look.text : Look.textSecondary
                font.family: index % 2 === 0 ? Look.mono : ""
                font.pixelSize: Look.fontBody
                font.weight: index % 2 === 0 ? Font.DemiBold : Font.Normal
                Layout.alignment: Qt.AlignTop
            }
        }
    }
    actions: [ Item { Layout.fillWidth: true }, Button { text: qsTr("Close"); onClicked: Ui.shortcutsOpen = false } ]
}
