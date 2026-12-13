// SPDX-License-Identifier: MIT
// FindingCard(id, title, sentence, quote, location?, series?, image?, window?, terms?, citedIn?).
// Clicking a verified card sets $series, $image, $window and $activeSentence, the same as
// Action([@Set($series, ...), @Set($image, ...), @Set($window, ...), @Set($activeSentence, ...)]),
// with values the guard has checked. A card that failed stays where it is, marked, and moves nothing.
import QtQuick
import QtQuick.Layouts
import OpenUI
import BurnTheReport

CardFrame {
    id: card
    property var props
    property var ui
    sentence: props.sentence ?? ""
    readonly property bool hasCitation: typeof props.series === "number" && typeof props.image === "number"
    readonly property var pin: App.pins[props.id ?? ""] ?? null
    readonly property bool reviewed: App.reviewed[props.id ?? ""] !== undefined
    objectName: "findingCard_" + (props.id ?? "")
    Accessible.name: (props.title ?? "") + ". " + (props.quote ?? "")
    onClicked: App.activateCard(card.statementId)

    ColumnLayout {
        width: parent.width
        spacing: 7
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            StatusMark { state: card.status; Layout.alignment: Qt.AlignTop; Layout.topMargin: 3 }
            Text {
                Layout.fillWidth: true
                text: props.title ?? ""
                color: card.failed ? Look.failed : Look.text
                font.pixelSize: Look.fontTitle
                font.weight: Font.DemiBold
                font.strikeout: card.failed
                wrapMode: Text.Wrap
            }
            Rectangle {
                // Reviewed: the reader's own tick.
                Layout.alignment: Qt.AlignTop
                implicitWidth: 20; implicitHeight: 20; radius: 4
                color: card.reviewed ? Look.verified : "transparent"
                border.width: 1
                border.color: card.reviewed ? Look.verified : Look.borderStrong
                visible: !card.failed && card.status === "verified"
                CheckGlyph { anchors.centerIn: parent; visible: card.reviewed; color: Look.accentText }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: App.markReviewed(props.id, !card.reviewed)
                }
                Accessible.role: Accessible.CheckBox
                Accessible.name: qsTr("Reviewed")
            }
        }
        Text {
            Layout.fillWidth: true
            text: "“" + (props.quote ?? "") + "”"
            color: Look.textSecondary
            font.pixelSize: Look.fontBody
            font.italic: true
            wrapMode: Text.Wrap
            lineHeight: 1.15
        }
        Flow {
            Layout.fillWidth: true
            spacing: 6
            SentenceTag { sentence: card.sentence }
            Pill {
                text: card.hasCitation ? qsTr("Se %1 · Im %2").arg(props.series).arg(props.image)
                      : card.pin ? qsTr("Located by you: Se %1 · Im %2").arg(card.pin.series).arg(card.pin.image)
                      : qsTr("Location not specified")
                // A failed card's image is not trusted: shown, but not as a link.
                tone: card.failed ? Look.textTertiary : card.hasCitation ? Look.accent : card.pin ? Look.verified : Look.textTertiary
                filled: card.hasCitation && !card.failed
                font.family: card.hasCitation ? Look.mono : ""
            }
            Pill { visible: (props.window ?? "") !== ""; text: props.window ?? ""; tone: Look.textSecondary }
            Pill { visible: (props.location ?? "") !== "" && !card.hasCitation; text: props.location ?? ""; tone: Look.textSecondary }
            Repeater {
                model: NodeModel.of(props.terms)
                delegate: RenderNode {
                    required property var model
                    node: model.node !== undefined ? model.node : (model.modelData ?? null)
                }
            }
        }
        Problems { problems: card.failed ? card.problems : []; Layout.fillWidth: true }
    }
}
