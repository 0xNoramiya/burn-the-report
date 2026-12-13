// SPDX-License-Identifier: MIT
// Term(term, sentence): a jargon chip. Clicking sends @ToAssistant asking for an explanation for
// $audience in $lang; the answer arrives as an edit-mode patch that adds an Explainer.
import QtQuick
import QtQuick.Controls
import BurnTheReport

Rectangle {
    id: chip
    property var node
    property var props
    property var ui
    readonly property var verdict: App.verdicts[node ? node.statementId : ""] ?? null
    readonly property bool failed: verdict ? verdict.state === "failed" : false
    objectName: "term_" + (props.term ?? "")
    implicitWidth: label.implicitWidth + 16
    implicitHeight: label.implicitHeight + 6
    radius: 4
    color: hover.containsMouse ? Look.raisedHover : "transparent"
    border.width: 1
    border.color: failed ? Look.failed : Look.borderStrong
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Explain %1").arg(props.term ?? "")
    Text {
        id: label
        anchors.centerIn: parent
        text: "? " + (props.term ?? "")
        color: chip.failed ? Look.failed : Look.accent
        font.pixelSize: Look.fontSmall + 1
        font.strikeout: chip.failed
    }
    MouseArea {
        id: hover
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        enabled: !chip.failed && !App.streaming
        // The request goes to the model in English; its answer is in $lang.
        // A message to the model, not text on screen: it stays in the prompt's language.
        onClicked: chip.ui.triggerAction("Explain \"" + chip.props.term + "\" (" + chip.props.sentence + ")")
    }
    ToolTip.visible: hover.containsMouse
    ToolTip.delay: 500
    ToolTip.text: qsTr("Ask what this means")
}
