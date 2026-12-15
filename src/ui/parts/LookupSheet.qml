// SPDX-License-Identifier: MIT
// Before a Monid lookup: the request body, byte for byte, where it goes and what it costs.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BurnTheReport

Sheet {
    id: sheet
    objectName: "lookupSheet"
    readonly property var draft: App.lookupDraft
    width: Math.min(parent ? parent.width - 80 : 780, 780)
    height: Math.min(parent ? parent.height - 80 : 560, 560)
    step: qsTr("Look up on %1").arg(draft.sourceName ?? "")
    title: qsTr("Exactly this leaves the computer")
    subtitle: qsTr("%1 bytes to %2. Only the words “%3”, which the guard found in the report: nothing else from it, no numbers, no images. Monid fetches the answer from %4 and charges $%5 from your Monid wallet.")
                .arg(draft.bytes ?? 0).arg(draft.url ?? "").arg(draft.term ?? "").arg(draft.sourceName ?? "")
                .arg(Number(draft.price ?? 0).toString())

    ColumnLayout {
        anchors.fill: parent
        spacing: 10
        Text { text: qsTr("The exact bytes"); color: Look.textSecondary; font.pixelSize: Look.fontSmall; font.weight: Font.Bold }
        TextArea {
            objectName: "lookupPayload"
            Layout.fillWidth: true
            readOnly: true
            selectByMouse: true
            text: sheet.draft.body ?? ""
            wrapMode: TextEdit.WrapAnywhere
            color: Look.text
            font.family: Look.mono
            font.pixelSize: Look.fontSmall + 1
            background: Rectangle { color: Look.sunk; radius: 6; border.width: 1; border.color: Look.border }
        }
        Text {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: App.demo ? qsTr("Demo: nothing is sent. A Monid lookup recorded with these exact bytes is replayed.")
                           : qsTr("What comes back is shown under the card, marked as not from the report. The guard does not check it.")
            color: App.demo ? Look.checking : Look.textTertiary
            font.pixelSize: Look.fontSmall + 1
        }
        Item { Layout.fillHeight: true }
    }
    actions: [
        Item { Layout.fillWidth: true },
        Button { text: qsTr("Cancel"); flat: true; onClicked: App.cancelLookup() },
        Button {
            objectName: "lookupSendButton"
            text: App.demo ? qsTr("Replay the recorded lookup") : qsTr("Look it up")
            highlighted: true
            onClicked: App.confirmLookup()
        }
    ]
}
