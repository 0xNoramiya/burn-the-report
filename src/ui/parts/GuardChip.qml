// SPDX-License-Identifier: MIT
// The guard's summary in the top bar: "14 cards verified · 0 failed · 0 unmapped sentences".
// Clicking lists every problem.
import QtQuick
import QtQuick.Controls
import BurnTheReport

Rectangle {
    id: chip
    objectName: "guardChip"
    readonly property bool bad: App.failed > 0 || App.unmapped > 0 || App.blockedActions.length > 0
    readonly property color tone: !App.hasCards ? Look.textTertiary : bad ? Look.failed : App.streaming ? Look.checking : Look.verified
    implicitWidth: row.implicitWidth + 22
    implicitHeight: 30
    radius: 15
    color: Qt.rgba(tone.r, tone.g, tone.b, hover.containsMouse ? 0.22 : 0.13)
    border.width: 1
    border.color: Qt.rgba(tone.r, tone.g, tone.b, 0.5)
    Behavior on color { ColorAnimation { duration: Look.fast } }
    Accessible.role: Accessible.Button
    Accessible.name: App.guardText
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 8
        StatusMark {
            anchors.verticalCenter: parent.verticalCenter
            state: !App.hasCards || App.streaming ? "checking" : chip.bad ? "failed" : "verified"
        }
        Text {
            objectName: "guardText"
            anchors.verticalCenter: parent.verticalCenter
            text: App.guardText
            color: Look.text
            font.pixelSize: Look.fontBody - 1
            font.weight: Font.Medium
        }
    }
    MouseArea {
        id: hover
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: Ui.guardSheetOpen = true
    }
    ToolTip.visible: hover.containsMouse
    ToolTip.delay: 600
    ToolTip.text: qsTr("Nothing added. Nothing flipped. Nothing dropped. Click to see every check.")
}
