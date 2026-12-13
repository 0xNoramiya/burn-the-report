// SPDX-License-Identifier: MIT
import QtQuick
import BurnTheReport

Rectangle {
    id: toast
    property string text: ""
    width: Math.min(label.implicitWidth + 32, parent ? parent.width - 40 : 600)
    height: label.implicitHeight + 18
    radius: 8
    color: Look.raised
    border.width: 1
    border.color: Look.borderStrong
    opacity: 0
    visible: opacity > 0
    function show(t) { text = t; anim.restart() }
    Text {
        id: label
        anchors.centerIn: parent
        width: Math.min(implicitWidth, toast.parent ? toast.parent.width - 72 : 560)
        text: toast.text
        color: Look.text
        font.pixelSize: Look.fontBody
        wrapMode: Text.Wrap
    }
    SequentialAnimation {
        id: anim
        NumberAnimation { target: toast; property: "opacity"; to: 1; duration: Look.fast }
        PauseAnimation { duration: 3600 }
        NumberAnimation { target: toast; property: "opacity"; to: 0; duration: 400 }
    }
}
