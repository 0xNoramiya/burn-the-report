// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BurnTheReport

Sheet {
    id: sheet
    objectName: "pasteSheet"
    title: qsTr("Paste the report")
    subtitle: qsTr("All of it, header and sign-off included: identifiers are found and shown to you next, and only Clinical history to Impression is sent.")
    ScrollView {
        anchors.fill: parent
        TextArea {
            id: area
            objectName: "pasteArea"
            wrapMode: TextEdit.Wrap
            placeholderText: qsTr("FINDINGS:\n...\n\nIMPRESSION:\n...")
            color: Look.text
            font.family: Look.mono
            font.pixelSize: Look.fontBody
            background: Rectangle { color: Look.sunk; radius: 6; border.width: 1; border.color: Look.border }
        }
    }
    onOpened: { area.text = ""; area.forceActiveFocus() }
    actions: [
        Button { text: qsTr("Cancel"); flat: true; onClicked: sheet.close() },
        Item { Layout.fillWidth: true },
        Button {
            text: qsTr("Continue")
            highlighted: true
            enabled: area.text.trim().length > 0
            onClicked: { App.pasteReport(area.text); sheet.close() }
        }
    ]
}
