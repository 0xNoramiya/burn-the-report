// SPDX-License-Identifier: MIT
// Note(sentence, quote, label): a sentence that is neither a finding nor a negative.
import QtQuick
import QtQuick.Layouts
import BurnTheReport

CardFrame {
    id: card
    property var props
    property var ui
    sentence: props.sentence ?? ""
    padding: 9
    color: failed ? Look.failedBg : isActive ? Look.active : "transparent"
    onClicked: App.activateCard(card.statementId)
    ColumnLayout {
        width: parent.width
        spacing: 4
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            StatusMark { state: card.status }
            Text {
                Layout.fillWidth: true
                text: props.label ?? ""
                color: card.failed ? Look.failed : Look.textSecondary
                font.pixelSize: Look.fontBody
                font.strikeout: card.failed
                wrapMode: Text.Wrap
            }
            SentenceTag { sentence: card.sentence }
        }
        Problems { problems: card.failed ? card.problems : []; Layout.fillWidth: true }
    }
}
