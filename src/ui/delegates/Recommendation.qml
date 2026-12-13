// SPDX-License-Identifier: MIT
// Recommendation(sentence, quote): only what the report itself recommends, as its own words.
import QtQuick
import QtQuick.Layouts
import BurnTheReport

CardFrame {
    id: card
    property var props
    property var ui
    sentence: props.sentence ?? ""
    onClicked: App.activateCard(card.statementId)
    ColumnLayout {
        width: parent.width
        spacing: 6
        RowLayout {
            spacing: 8
            StatusMark { state: card.status }
            Text {
                text: qsTr("The report recommends")
                color: Look.textSecondary
                font.pixelSize: Look.fontSmall
                font.weight: Font.Bold
            }
            SentenceTag { sentence: card.sentence }
        }
        Text {
            Layout.fillWidth: true
            text: props.quote ?? ""
            color: card.failed ? Look.failed : Look.text
            font.pixelSize: Look.fontBody
            font.strikeout: card.failed
            wrapMode: Text.Wrap
        }
        Problems { problems: card.failed ? card.problems : []; Layout.fillWidth: true }
    }
}
