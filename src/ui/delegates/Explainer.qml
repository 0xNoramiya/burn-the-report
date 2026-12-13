// SPDX-License-Identifier: MIT
// Explainer(term, sentence, text): a plain explanation of a term, checked like every card. The
// closing line is the app's, from the language pack, never the model's.
import QtQuick
import QtQuick.Layouts
import BurnTheReport

CardFrame {
    id: card
    property var props
    property var ui
    sentence: props.sentence ?? ""
    clickable: false
    color: failed ? Look.failedBg : Look.sunk
    ColumnLayout {
        width: parent.width
        spacing: 6
        RowLayout {
            spacing: 8
            StatusMark { state: card.status }
            Text {
                text: props.term ?? ""
                color: Look.text
                font.pixelSize: Look.fontBody
                font.weight: Font.DemiBold
            }
            SentenceTag { sentence: card.sentence }
        }
        Text {
            Layout.fillWidth: true
            text: props.text ?? ""
            color: card.failed ? Look.failed : Look.text
            font.pixelSize: Look.fontBody
            font.strikeout: card.failed
            wrapMode: Text.Wrap
            lineHeight: 1.2
        }
        Text {
            Layout.fillWidth: true
            visible: !card.failed && card.status === "verified" && App.audience === "patient"
            text: App.closingLine
            color: Look.textSecondary
            font.pixelSize: Look.fontSmall + 1
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
        }
        Problems { problems: card.failed ? card.problems : []; Layout.fillWidth: true }
    }
}
