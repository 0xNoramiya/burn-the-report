// SPDX-License-Identifier: MIT
// A failure never takes the viewer with it: it is said here, with a retry and an offline replay.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BurnTheReport

Rectangle {
    objectName: "errorBar"
    visible: App.error !== ""
    implicitHeight: visible ? row.implicitHeight + 16 : 0
    color: Look.failedBg
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Look.failed }
    RowLayout {
        id: row
        anchors.verticalCenter: parent.verticalCenter
        x: 16
        width: parent.width - 32
        spacing: 10
        Text {
            Layout.fillWidth: true
            text: App.error
            color: Look.text
            font.pixelSize: Look.fontBody
            wrapMode: Text.Wrap
        }
        Button { visible: App.canRetry; text: qsTr("Retry"); onClicked: App.retry() }
        Button { visible: App.canReplay; text: qsTr("Replay offline"); flat: true; onClicked: App.replayOffline() }
        Button { visible: App.error.indexOf("API key") >= 0; text: qsTr("Settings"); flat: true; onClicked: Ui.settingsOpen = true }
        Button { text: qsTr("Dismiss"); flat: true; onClicked: App.dismissError() }
    }
}
