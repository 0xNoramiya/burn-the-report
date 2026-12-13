// SPDX-License-Identifier: MIT
// Every identifier found, highlighted in the report and listed. The reader decides; flagged long
// numbers wait for a decision.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BurnTheReport

Sheet {
    id: sheet
    objectName: "redactionSheet"
    step: qsTr("Step 2 of 3")
    title: qsTr("These will be replaced before anything is sent")
    subtitle: qsTr("Highlighted text is swapped for a placeholder such as [NAME]. The header and the sign-off are never sent at all. Untick anything that is not identifying.")

    readonly property var spans: App.spans
    readonly property int undecided: spans.filter(s => s.needsDecision).length

    function esc(t) { return t.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/  /g, " &nbsp;") }
    // One entry per line of the report, each with its spans clipped to it: inline highlights only,
    // so nothing can spread to a whole paragraph.
    function markedLines() {
        const t = App.transcription
        const out = []
        let lineStart = 0
        while (lineStart <= t.length) {
            let lineEnd = t.indexOf("\n", lineStart)
            if (lineEnd < 0) lineEnd = t.length
            let html = "", at = lineStart
            for (const s of spans) {
                const a = Math.max(s.start, lineStart), b = Math.min(s.end, lineEnd)
                if (b <= a) continue
                html += esc(t.slice(at, a))
                const bg = s.needsDecision ? (Look.dark ? "#5A4210" : "#FFE2A8") : s.redact ? (Look.dark ? "#4A3A6E" : "#E3D8F8") : (Look.dark ? "#22262C" : "#EEF0F2")
                html += "<span style=\"background-color:" + bg + ";\">" + esc(t.slice(a, b)) + "</span>"
                at = b
            }
            html += esc(t.slice(at, lineEnd))
            out.push(html === "" ? "&nbsp;" : html)
            lineStart = lineEnd + 1
        }
        return out
    }

    RowLayout {
        anchors.fill: parent
        spacing: 16
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 3
            color: Look.sunk
            radius: 6
            border.width: 1
            border.color: Look.border
            ListView {
                objectName: "redactionText"
                anchors.fill: parent
                anchors.margins: 10
                clip: true
                model: sheet.markedLines()
                ScrollBar.vertical: ScrollBar {}
                delegate: Text {
                    required property string modelData
                    width: ListView.view.width - 12
                    text: modelData
                    textFormat: Text.RichText
                    wrapMode: Text.Wrap
                    color: Look.text
                    font.family: Look.mono
                    font.pixelSize: Look.fontBody - 1
                    lineHeight: 1.1
                }
            }
        }
        ColumnLayout {
            Layout.fillHeight: true
            Layout.preferredWidth: 2
            spacing: 8
            Text {
                text: qsTr("%n found", "", sheet.spans.length) + (sheet.undecided ? "  ·  " + qsTr("%n to decide", "", sheet.undecided) : "")
                color: sheet.undecided ? Look.checking : Look.textSecondary
                font.pixelSize: Look.fontSmall
                font.weight: Font.Bold
            }
            ListView {
                objectName: "spanList"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 4
                model: sheet.spans
                ScrollBar.vertical: ScrollBar {}
                delegate: Rectangle {
                    required property var modelData
                    width: ListView.view.width
                    implicitHeight: spanRow.implicitHeight + 10
                    radius: 5
                    color: modelData.needsDecision ? Look.unmapped : Look.raised
                    border.width: 1
                    border.color: Look.border
                    RowLayout {
                        id: spanRow
                        x: 6; y: 5
                        width: parent.width - 12
                        CheckBox {
                            checked: modelData.redact
                            onToggled: App.setSpanRedacted(modelData.index, checked)
                        }
                        Column {
                            Layout.fillWidth: true
                            Text { width: parent.width; text: modelData.text; color: Look.text; font.family: Look.mono; font.pixelSize: Look.fontSmall + 1; elide: Text.ElideRight }
                            Text {
                                text: (modelData.redact ? "→ " + modelData.placeholder : qsTr("sent as written")) + (modelData.needsDecision ? "  ·  " + qsTr("long number: decide") : "")
                                color: modelData.needsDecision ? Look.checking : Look.textSecondary
                                font.pixelSize: Look.fontSmall
                            }
                        }
                    }
                }
            }
        }
    }
    actions: [
        Button { text: qsTr("Cancel"); flat: true; onClicked: App.cancelIngest() },
        Item { Layout.fillWidth: true },
        Button {
            objectName: "confirmRedaction"
            text: qsTr("Show me what will be sent")
            highlighted: true
            onClicked: App.confirmRedaction()
        }
    ]
}
