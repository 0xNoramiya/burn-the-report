// SPDX-License-Identifier: MIT
// NegativeChip(sentence, quote, label): something the report says is absent. Muted; clicking
// highlights its sentence. The quote is in the tooltip.
import QtQuick
import QtQuick.Controls
import BurnTheReport

Rectangle {
    id: chip
    property var node
    property var props
    property var ui
    readonly property var verdict: App.verdicts[node ? node.statementId : ""] ?? null
    readonly property string status: verdict ? verdict.state : "checking"
    readonly property bool failed: status === "failed"
    readonly property bool isActive: App.activeSentence === (props.sentence ?? "")
    objectName: "negativeChip_" + (node ? node.statementId : "")
    implicitWidth: row.implicitWidth + 18
    implicitHeight: row.implicitHeight + 10
    radius: height / 2
    color: failed ? Look.failedBg : isActive ? Look.active : hover.containsMouse ? Look.raisedHover : Look.sunk
    border.width: failed || isActive ? 1.5 : 1
    border.color: failed ? Look.failed : isActive ? Look.accent : Look.border
    Accessible.role: Accessible.Button
    Accessible.name: (props.label ?? "") + ". " + (props.quote ?? "")
    activeFocusOnTab: true
    Keys.onReturnPressed: App.activateCard(node.statementId)

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 6
        StatusMark { state: chip.status; anchors.verticalCenter: parent.verticalCenter }
        Text {
            text: props.label ?? ""
            color: chip.failed ? Look.failed : Look.textSecondary
            font.pixelSize: Look.fontBody - 1
            font.strikeout: chip.failed
            anchors.verticalCenter: parent.verticalCenter
        }
        SentenceTag { sentence: props.sentence ?? ""; anchors.verticalCenter: parent.verticalCenter }
    }
    MouseArea {
        id: hover
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: App.activateCard(chip.node.statementId)
    }
    ToolTip.visible: hover.containsMouse
    ToolTip.delay: 400
    ToolTip.text: chip.failed && chip.verdict ? chip.verdict.problems.map(p => p.message).join("\n")
                                               : "“" + (props.quote ?? "") + "”"
}
