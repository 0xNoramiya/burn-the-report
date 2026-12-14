// SPDX-License-Identifier: MIT
// "/": ask about the report. The answer is an edit-mode patch to the workspace, checked like the
// rest.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BurnTheReport

Popup {
    id: bar
    objectName: "askBar"
    parent: Overlay.overlay
    x: (parent.width - width) / 2
    y: parent.height * 0.18
    width: Math.min(parent.width - 80, 640)
    modal: true
    focus: true
    padding: 14
    Overlay.modal: Rectangle { color: Look.scrim }
    background: Rectangle { radius: 12; color: Look.panel; border.width: 1; border.color: Look.borderStrong }
    onOpened: { field.text = ""; field.forceActiveFocus() }
    ColumnLayout {
        anchors.fill: parent
        spacing: 10
        TextField {
            id: field
            objectName: "askField"
            Layout.fillWidth: true
            placeholderText: qsTr("Ask about the report, e.g. \"only show what's in the impression\"")
            font.pixelSize: Look.fontTitle
            onAccepted: { App.ask(text); Ui.askOpen = false }
        }
        Text {
            Layout.fillWidth: true
            visible: App.demo
            text: App.demoQuestions.length > 0
                  ? qsTr("The demo has a recorded reply for each of these:")
                  : qsTr("The demo has no recorded questions for this view. Press P to return to the clinician view, or add an API key in Settings to ask the model.")
            color: Look.textSecondary
            font.pixelSize: Look.fontSmall
            wrapMode: Text.Wrap
        }
        Flow {
            Layout.fillWidth: true
            spacing: 6
            Repeater {
                // The demo offers exactly the questions it has replies for; with a model, two examples.
                model: App.demo ? App.demoQuestions
                                : [qsTr("Only show what's in the impression"), qsTr("What does midline shift mean?")]
                delegate: Button {
                    required property string modelData
                    required property int index
                    objectName: "askSuggestion_" + index
                    text: modelData
                    flat: !App.demo
                    font.pixelSize: Look.fontSmall
                    onClicked: { App.ask(modelData); Ui.askOpen = false }
                }
            }
        }
        Text {
            Layout.fillWidth: true
            text: qsTr("Answers change the cards, and every change is checked against the report again.")
            color: Look.textTertiary
            font.pixelSize: Look.fontSmall
            wrapMode: Text.Wrap
        }
    }
}
