// SPDX-License-Identifier: MIT
// Recognized text goes to the reader first: the guard checks every card against this text, so a
// misread number is fixed here, not discovered later.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BurnTheReport

Sheet {
    id: sheet
    objectName: "transcriptionSheet"
    step: qsTr("Step 1 of 3")
    title: qsTr("Check the text against the paper")
    subtitle: qsTr("This text was recognized from %1. The cards will be checked against it word for word, so correct anything misread now.")
                .arg(App.transcriptionOrigin === "pdf-ocr" ? qsTr("a scanned PDF") : qsTr("a photo"))
    ScrollView {
        anchors.fill: parent
        TextArea {
            id: text
            objectName: "transcriptionText"
            text: App.transcription
            wrapMode: TextEdit.Wrap
            color: Look.text
            selectByMouse: true
            font.family: Look.mono
            font.pixelSize: Look.fontBody
            background: Rectangle { color: Look.sunk; radius: 6; border.width: 1; border.color: Look.border }
        }
    }
    actions: [
        Button { text: qsTr("Cancel"); flat: true; onClicked: App.cancelIngest() },
        Item { Layout.fillWidth: true },
        Button { text: qsTr("The text matches the paper"); highlighted: true; onClicked: App.confirmTranscription(text.text) }
    ]
}
