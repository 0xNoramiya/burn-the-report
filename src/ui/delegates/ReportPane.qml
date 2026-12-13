// SPDX-License-Identifier: MIT
// ReportPane(): the report as written, sentence by sentence with its ids. The active sentence is
// highlighted (and pulses when a card is clicked), unmapped sentences are marked, and lines that
// never leave the computer (the header and the sign-off) say so.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BurnTheReport

Rectangle {
    id: root
    property var node
    property var props
    property var ui
    color: Look.panel
    implicitHeight: 240

    readonly property var sentences: App.sentences
    readonly property string active: App.activeSentence

    function indexOf(id) {
        for (let i = 0; i < sentences.length; ++i) if (sentences[i].id === id) return i
        return -1
    }
    onActiveChanged: {
        const i = indexOf(active)
        if (i >= 0) list.positionViewAtIndex(i, ListView.Contain)
    }

    RowLayout {
        id: head
        x: 14; width: parent.width - 28; height: 34
        spacing: 10
        Text {
            text: qsTr("Report")
            color: Look.text
            font.pixelSize: Look.fontTitle
            font.weight: Font.DemiBold
        }
        Text {
            visible: App.unmapped > 0
            text: qsTr("%n unmapped", "", App.unmapped)
            color: Look.checking
            font.pixelSize: Look.fontSmall
        }
        Item { Layout.fillWidth: true }
        Text {
            text: qsTr("R hides this pane")
            color: Look.textTertiary
            font.pixelSize: Look.fontSmall
        }
    }

    ListView {
        id: list
        objectName: "reportList"
        anchors { top: head.bottom; left: parent.left; right: parent.right; bottom: parent.bottom }
        clip: true
        model: root.sentences
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        section.property: "section"
        section.delegate: Text {
            required property string section
            leftPadding: 14
            topPadding: 8
            bottomPadding: 2
            text: ({ preamble: qsTr("Header (not sent)"), history: qsTr("Clinical history"), technique: qsTr("Technique"),
                     comparison: qsTr("Comparison"), findings: qsTr("Findings"), impression: qsTr("Impression"),
                     signoff: qsTr("Sign-off (not sent)") })[section] ?? section
            color: Look.textTertiary
            font.pixelSize: Look.fontSmall
            font.weight: Font.Bold
            font.capitalization: Font.AllUppercase
            font.letterSpacing: 0.6
        }
        delegate: Rectangle {
            id: row
            required property var modelData
            required property int index
            readonly property bool isActive: modelData.id === root.active
            width: ListView.view.width
            implicitHeight: line.implicitHeight + 8
            color: isActive ? Look.active : modelData.unmapped ? Look.unmapped : (hover.hovered ? Look.raisedHover : "transparent")
            Behavior on color { ColorAnimation { duration: Look.fast } }

            Rectangle {
                id: pulse
                anchors.fill: parent
                color: Look.pulse
                opacity: 0
                SequentialAnimation {
                    id: pulseAnim
                    NumberAnimation { target: pulse; property: "opacity"; to: 0.9; duration: 120 }
                    NumberAnimation { target: pulse; property: "opacity"; to: 0; duration: 700; easing.type: Easing.OutCubic }
                }
                Connections {
                    target: Ui
                    function onPulseSerialChanged() { if (Ui.pulseSentence === row.modelData.id) pulseAnim.restart() }
                }
            }
            Rectangle { width: 3; height: parent.height; color: Look.accent; visible: row.isActive }

            RowLayout {
                id: line
                x: 14; y: 4
                width: parent.width - 28
                spacing: 10
                Text {
                    Layout.alignment: Qt.AlignTop
                    Layout.preferredWidth: 34
                    text: row.modelData.id
                    color: row.modelData.unmapped ? Look.checking : Look.textTertiary
                    font.family: Look.mono
                    font.pixelSize: Look.fontSmall
                    topPadding: 2
                }
                Text {
                    Layout.fillWidth: true
                    text: row.modelData.text
                    wrapMode: Text.Wrap
                    color: row.modelData.withheld === true ? Look.failed : row.modelData.sent ? Look.text : Look.textTertiary
                    font.strikeout: row.modelData.withheld === true
                    font.pixelSize: Look.fontBody
                    lineHeight: 1.15
                }
                Pill {
                    Layout.alignment: Qt.AlignTop
                    visible: row.modelData.unmapped
                    text: qsTr("unmapped")
                    tone: Look.checking
                    filled: true
                }
                Pill {
                    objectName: "withheld_" + row.modelData.id
                    Layout.alignment: Qt.AlignTop
                    visible: row.modelData.withheld === true
                    text: qsTr("withheld: reads like an instruction to a model")
                    tone: Look.failed
                    filled: true
                }
            }
            HoverHandler { id: hover }
            TapHandler {
                onTapped: App.activateSentence(row.modelData.id)
            }
        }
        Text {
            anchors.centerIn: parent
            visible: list.count === 0
            text: qsTr("Add the report: paste, open a PDF, or photograph it")
            color: Look.textSecondary
            font.pixelSize: Look.fontBody
        }
    }
}
