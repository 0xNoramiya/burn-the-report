// SPDX-License-Identifier: MIT
// A card-shaped placeholder while the stream is running, so cards land where the skeleton was.
import QtQuick
import BurnTheReport

Rectangle {
    id: root
    implicitHeight: 74
    radius: Look.radius
    color: Look.raised
    border.width: 1
    border.color: Look.border
    opacity: 0.8
    Column {
        x: 14; y: 14
        width: parent.width - 28
        spacing: 9
        Rectangle { width: parent.width * 0.55; height: 10; radius: 3; color: Look.border }
        Rectangle { width: parent.width * 0.9; height: 8; radius: 3; color: Look.sunk }
        Rectangle { width: parent.width * 0.7; height: 8; radius: 3; color: Look.sunk }
    }
    SequentialAnimation on opacity {
        running: root.visible
        loops: Animation.Infinite
        NumberAnimation { to: 0.45; duration: 700; easing.type: Easing.InOutSine }
        NumberAnimation { to: 0.8; duration: 700; easing.type: Easing.InOutSine }
    }
}
