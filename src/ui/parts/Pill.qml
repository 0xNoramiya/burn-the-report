// SPDX-License-Identifier: MIT
import QtQuick
import BurnTheReport

Rectangle {
    id: pill
    property alias text: label.text
    property color tone: Look.textSecondary
    property bool filled: false
    property alias font: label.font
    implicitWidth: label.implicitWidth + 14
    implicitHeight: label.implicitHeight + 6
    radius: height / 2
    color: filled ? Qt.rgba(tone.r, tone.g, tone.b, 0.16) : "transparent"
    border.width: 1
    border.color: Qt.rgba(tone.r, tone.g, tone.b, filled ? 0.0 : 0.55)
    Text {
        id: label
        anchors.centerIn: parent
        color: pill.tone
        font.pixelSize: Look.fontSmall
        font.weight: Font.Medium
    }
}
