// SPDX-License-Identifier: MIT
// A card's guard status: a dot and, when asked, a word. Shape as well as colour tells them apart.
import QtQuick
import BurnTheReport

Row {
    id: root
    property string state: "checking"   // verified, failed, checking
    property bool showText: false
    spacing: 5
    readonly property color tone: state === "verified" ? Look.verified : state === "failed" ? Look.failed : Look.checking

    Item {
        width: 12; height: 12
        anchors.verticalCenter: parent.verticalCenter
        Rectangle {
            anchors.centerIn: parent
            width: 9; height: 9; radius: root.state === "failed" ? 1 : 4.5
            rotation: root.state === "failed" ? 45 : 0
            color: root.state === "checking" ? "transparent" : root.tone
            border.width: root.state === "checking" ? 1.5 : 0
            border.color: root.tone
            SequentialAnimation on opacity {
                running: root.state === "checking"
                loops: Animation.Infinite
                NumberAnimation { to: 0.35; duration: 520; easing.type: Easing.InOutSine }
                NumberAnimation { to: 1; duration: 520; easing.type: Easing.InOutSine }
            }
        }
    }
    Text {
        visible: root.showText
        anchors.verticalCenter: parent.verticalCenter
        text: root.state === "verified" ? qsTr("Verified") : root.state === "failed" ? qsTr("Not in report") : qsTr("Checking")
        color: root.tone
        font.pixelSize: Look.fontSmall
        font.weight: Font.DemiBold
    }
}
