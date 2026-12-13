// SPDX-License-Identifier: MIT
// Every problem the guard found, and what it checks.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BurnTheReport

Sheet {
    id: sheet
    objectName: "guardSheet"
    title: App.guardText
    subtitle: qsTr("Each card names its sentence and quotes it exactly. The guard checks the quote is in the sentence, that nothing negated became a finding, that sides and numbers match, that the cited image exists, and that every Findings and Impression sentence is claimed.")
    width: Math.min(parent ? parent.width - 80 : 800, 760)
    ListView {
        anchors.fill: parent
        clip: true
        spacing: 8
        model: App.problems
        ScrollBar.vertical: ScrollBar {}
        delegate: Rectangle {
            required property var modelData
            width: ListView.view.width
            implicitHeight: col.implicitHeight + 16
            radius: 6
            color: Look.raised
            border.width: 1
            border.color: modelData.code === "coverage.unmapped" ? Look.checking : Look.failed
            ColumnLayout {
                id: col
                x: 10; y: 8
                width: parent.width - 20
                spacing: 4
                RowLayout {
                    spacing: 8
                    Text { text: modelData.code; color: modelData.code === "coverage.unmapped" ? Look.checking : Look.failed; font.family: Look.mono; font.pixelSize: Look.fontSmall }
                    SentenceTag { sentence: modelData.sentence ?? "" }
                    Text { visible: (modelData.cardId ?? "") !== ""; text: (modelData.component ?? "") + " " + (modelData.cardId ?? ""); color: Look.textTertiary; font.pixelSize: Look.fontSmall }
                }
                Text { Layout.fillWidth: true; text: modelData.message; color: Look.text; font.pixelSize: Look.fontBody; wrapMode: Text.Wrap }
                Text { Layout.fillWidth: true; visible: (modelData.quote ?? "") !== ""; text: "“" + (modelData.quote ?? "") + "”"; color: Look.textSecondary; font.italic: true; font.pixelSize: Look.fontSmall + 1; wrapMode: Text.Wrap }
            }
            MouseArea {
                anchors.fill: parent
                enabled: (modelData.sentence ?? "") !== ""
                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: { App.activateSentence(modelData.sentence); Ui.guardSheetOpen = false }
            }
        }
        Text {
            anchors.centerIn: parent
            visible: parent.count === 0
            width: parent.width * 0.8
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: App.hasCards ? qsTr("No problems. Every card is in the report, and every Findings and Impression sentence has a card.") : qsTr("No cards yet.")
            color: App.hasCards ? Look.verified : Look.textSecondary
            font.pixelSize: Look.fontTitle
        }
    }
    actions: [
        Text { text: qsTr("The log of every check is in %1").arg(App.guardLogFolder); color: Look.textTertiary; font.pixelSize: Look.fontSmall; Layout.fillWidth: true; elide: Text.ElideMiddle },
        Button { text: qsTr("Close"); onClicked: Ui.guardSheetOpen = false }
    ]
}
