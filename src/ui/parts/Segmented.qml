// SPDX-License-Identifier: MIT
// Two or three choices, one selected: the audience switch.
import QtQuick
import BurnTheReport

Rectangle {
    id: root
    property var options: []   // [{key, label, tip}]
    property string current: ""
    property bool enabled: true
    signal picked(string key)
    implicitWidth: row.implicitWidth + 4
    implicitHeight: 30
    radius: 7
    color: Look.sunk
    border.width: 1
    border.color: Look.border
    opacity: enabled ? 1 : 0.5
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 2
        Repeater {
            model: root.options
            delegate: Rectangle {
                id: seg
                required property var modelData
                readonly property bool on: root.current === modelData.key
                objectName: "segment_" + modelData.key
                width: label.implicitWidth + 24
                height: 26
                radius: 5
                color: on ? Look.accent : hover.containsMouse && root.enabled ? Look.raisedHover : "transparent"
                Behavior on color { ColorAnimation { duration: Look.fast } }
                Text {
                    id: label
                    anchors.centerIn: parent
                    text: seg.modelData.label
                    color: seg.on ? Look.accentText : Look.textSecondary
                    font.pixelSize: Look.fontBody - 1
                    font.weight: seg.on ? Font.DemiBold : Font.Medium
                }
                MouseArea {
                    id: hover
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: root.enabled
                    cursorShape: Qt.PointingHandCursor
                    onClicked: if (!seg.on) root.picked(seg.modelData.key)
                }
                Accessible.role: Accessible.RadioButton
                Accessible.name: seg.modelData.label
                Accessible.checked: seg.on
            }
        }
    }
}
