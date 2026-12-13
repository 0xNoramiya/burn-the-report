// SPDX-License-Identifier: MIT
// "S14": the sentence a card comes from, in the same type as the report pane uses.
import QtQuick
import BurnTheReport

Rectangle {
    property string sentence
    implicitWidth: label.implicitWidth + 10
    implicitHeight: label.implicitHeight + 4
    radius: 3
    color: Look.sunk
    border.width: 1
    border.color: Look.border
    visible: sentence !== ""
    Text {
        id: label
        anchors.centerIn: parent
        text: parent.sentence
        color: Look.textSecondary
        font.family: Look.mono
        font.pixelSize: Look.fontSmall - 1
    }
}
