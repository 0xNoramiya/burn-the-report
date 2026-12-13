// SPDX-License-Identifier: MIT
// The outbound payload inspector: the request body, byte for byte, as it will be sent.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BurnTheReport

Sheet {
    id: sheet
    objectName: "payloadSheet"
    step: qsTr("Step 3 of 3")
    title: qsTr("Exactly this leaves the computer")
    subtitle: qsTr("%1 bytes to %2. The system prompt, the redacted sentences and the series index: no images, no file headers, no names, no dates.")
                .arg(App.payloadBytes.toLocaleString(Qt.locale(), "f", 0)).arg(App.payloadUrl)
    property bool readable: false

    ColumnLayout {
        anchors.fill: parent
        spacing: 8
        RowLayout {
            spacing: 10
            Text { text: sheet.readable ? qsTr("Readable view (line breaks added)") : qsTr("The exact bytes"); color: Look.textSecondary; font.pixelSize: Look.fontSmall; font.weight: Font.Bold }
            Item { Layout.fillWidth: true }
            Switch { text: qsTr("Readable"); checked: sheet.readable; onToggled: sheet.readable = checked }
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            TextArea {
                objectName: "payloadText"
                readOnly: true
                selectByMouse: true
                text: sheet.readable ? JSON.stringify(JSON.parse(App.payload || "{}"), null, 2) : App.payload
                wrapMode: TextEdit.WrapAnywhere
                color: Look.text
                font.family: Look.mono
                font.pixelSize: Look.fontSmall + 1
                background: Rectangle { color: Look.sunk; radius: 6; border.width: 1; border.color: Look.border }
            }
        }
    }
    actions: [
        Button { text: qsTr("Back to redaction"); flat: true; onClicked: App.backToRedaction() },
        Item { Layout.fillWidth: true },
        Button { text: qsTr("Cancel"); flat: true; onClicked: App.cancelIngest() },
        Button {
            objectName: "sendButton"
            text: App.demo ? qsTr("Replay the recorded reply") : qsTr("Send")
            highlighted: true
            onClicked: App.send()
        }
    ]
}
