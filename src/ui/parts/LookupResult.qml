// SPDX-License-Identifier: MIT
// One Monid lookup under a card: Wikipedia's lead paragraph, or the first papers Google Scholar
// lists. Shown as plain text, marked as not from the report: the guard checks the report's cards,
// not the web.
import QtQuick
import QtQuick.Layouts
import BurnTheReport

Rectangle {
    id: box
    property var result: null
    readonly property string state_: result ? result.state : ""
    readonly property bool wikipedia: result ? result.source === "wikipedia" : false
    objectName: "lookupResult_" + (result ? result.source : "")
    implicitHeight: col.implicitHeight + 20
    radius: Look.radiusSmall
    color: Look.panel
    border.width: 1
    border.color: Look.border

    component Link: Text {
        id: link
        property string url
        color: Look.accent
        font.pixelSize: Look.fontSmall + 1
        font.underline: hover.containsMouse
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        MouseArea {
            id: hover
            anchors.fill: parent
            hoverEnabled: true
            enabled: link.url !== ""
            cursorShape: Qt.PointingHandCursor
            onClicked: Qt.openUrlExternally(link.url)
        }
    }

    ColumnLayout {
        id: col
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 10 }
        spacing: 6
        Flow {
            Layout.fillWidth: true
            spacing: 8
            Text {
                text: qsTr("%1, through Monid").arg(box.result ? box.result.sourceName ?? "" : "")
                color: Look.textSecondary
                font.pixelSize: Look.fontSmall
                font.weight: Font.Bold
            }
            Text {
                text: qsTr("Not from the report. Not checked by the guard.")
                color: Look.checking
                font.pixelSize: Look.fontSmall
            }
        }
        Text {
            visible: box.state_ === "loading"
            text: qsTr("Looking up “%1”…").arg(box.result ? box.result.term ?? "" : "")
            color: Look.textTertiary
            font.pixelSize: Look.fontBody
        }
        Text {
            Layout.fillWidth: true
            visible: box.state_ === "failed"
            text: box.result ? box.result.error ?? "" : ""
            textFormat: Text.PlainText
            color: Look.failed
            font.pixelSize: Look.fontBody
            wrapMode: Text.Wrap
        }
        // Wikipedia
        Text {
            visible: box.state_ === "done" && box.wikipedia
            text: box.result ? box.result.title ?? "" : ""
            textFormat: Text.PlainText
            color: Look.text
            font.pixelSize: Look.fontBody
            font.weight: Font.DemiBold
        }
        Text {
            Layout.fillWidth: true
            visible: box.state_ === "done" && box.wikipedia
            text: box.result ? box.result.text ?? "" : ""
            textFormat: Text.PlainText
            color: Look.text
            font.pixelSize: Look.fontBody
            wrapMode: Text.Wrap
            lineHeight: 1.2
        }
        Link {
            visible: box.state_ === "done" && box.wikipedia && url !== ""
            text: qsTr("Open the article on Wikipedia")
            url: box.result ? box.result.link ?? "" : ""
        }
        // Google Scholar
        Repeater {
            model: box.state_ === "done" && !box.wikipedia ? box.result.papers ?? [] : []
            delegate: ColumnLayout {
                id: paper
                required property var modelData
                Layout.fillWidth: true
                spacing: 2
                Link {
                    Layout.fillWidth: true
                    text: paper.modelData.title
                    url: paper.modelData.link
                    font.pixelSize: Look.fontBody
                    font.weight: Font.DemiBold
                }
                Text {
                    Layout.fillWidth: true
                    text: paper.modelData.citedBy >= 0
                          ? qsTr("%1 · cited by %2").arg(paper.modelData.info).arg(paper.modelData.citedBy)
                          : paper.modelData.info
                    textFormat: Text.PlainText
                    color: Look.textSecondary
                    font.pixelSize: Look.fontSmall
                    wrapMode: Text.Wrap
                }
            }
        }
    }
}
