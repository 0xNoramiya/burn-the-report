// SPDX-License-Identifier: MIT
// Study, guard chip, audience and language, the model (or "Local"), and the app's actions.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BurnTheReport

Rectangle {
    id: bar
    signal openStudy()
    signal addReport()
    signal exportPdf()
    implicitHeight: 52
    color: Look.panel
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Look.border }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 12
        spacing: 14
        Row {
            spacing: 9
            Rectangle {
                width: 22; height: 22; radius: 5
                anchors.verticalCenter: parent.verticalCenter
                gradient: Gradient {
                    GradientStop { position: 0; color: "#F08A3C" }
                    GradientStop { position: 1; color: "#C2412D" }
                }
                Text { anchors.centerIn: parent; text: "B"; color: "white"; font.pixelSize: 13; font.weight: Font.Black }
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Burn the Report")
                color: Look.text
                font.pixelSize: Look.fontTitle
                font.weight: Font.Bold
            }
        }
        Rectangle { width: 1; height: 24; color: Look.border }
        Column {
            Layout.preferredWidth: Math.min(implicitWidth, 300)
            Layout.maximumWidth: 300
            visible: App.hasStudy
            Text {
                width: Math.min(implicitWidth, 300)
                text: App.studyDescription
                color: Look.text
                font.pixelSize: Look.fontBody
                font.weight: Font.Medium
                elide: Text.ElideRight
            }
            Text { text: App.studySummary; color: Look.textSecondary; font.pixelSize: Look.fontSmall }
        }
        Button {
            visible: !App.hasStudy
            text: qsTr("Open study")
            flat: true
            onClicked: bar.openStudy()
        }
        Item { Layout.fillWidth: true }
        GuardChip { visible: App.hasReport }
        Item { Layout.fillWidth: true }

        Segmented {
            objectName: "audienceSwitch"
            visible: App.hasReport
            enabled: !App.streaming && App.hasCards
            current: App.audience
            options: [{ key: "clinician", label: qsTr("Clinician") }, { key: "patient", label: qsTr("Patient") }]
            onPicked: key => App.setAudience(key)
            HoverHandler { id: audienceHover }
            ToolTip.visible: audienceHover.hovered
            ToolTip.delay: 600
            ToolTip.text: qsTr("Clinician: the report's own words. Patient: plain language, checked the same way (P).")
        }
        ComboBox {
            visible: App.hasReport && App.languages.length > 1
            model: App.languages
            currentIndex: App.languages.indexOf(App.lang)
            onActivated: index => App.setLang(App.languages[index])
            implicitWidth: 76
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Language of the patient view")
        }
        Rectangle {
            implicitWidth: modelRow.implicitWidth + 16
            implicitHeight: 26
            radius: 13
            color: Look.sunk
            border.width: 1
            border.color: Look.border
            Row {
                id: modelRow
                anchors.centerIn: parent
                spacing: 6
                Rectangle {
                    width: 7; height: 7; radius: 3.5
                    anchors.verticalCenter: parent.verticalCenter
                    color: App.demo ? Look.checking : App.local ? Look.verified : Look.accent
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: App.demo ? qsTr("Demo: no network") : App.local ? qsTr("Local: %1").arg(App.modelLabel) : App.modelLabel
                    color: Look.textSecondary
                    font.pixelSize: Look.fontSmall
                }
            }
            HoverHandler { id: modelHover }
            ToolTip.visible: modelHover.hovered
            ToolTip.text: App.demo ? qsTr("Replays a recorded reply. Nothing is sent anywhere.")
                        : App.local ? qsTr("A model on this computer. Nothing leaves it.")
                        : qsTr("The model the redacted report is sent to. Change it in Settings.")
        }
        ToolButton {
            text: qsTr("Report")
            onClicked: bar.addReport()
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Add or replace the report")
        }
        ToolButton {
            text: qsTr("Export")
            enabled: App.hasCards && !App.streaming
            onClicked: bar.exportPdf()
            ToolTip.visible: hovered
            ToolTip.text: qsTr("PDF of the verified cards (E)")
        }
        ToolButton {
            objectName: "settingsButton"
            text: qsTr("Settings")
            onClicked: Ui.settingsOpen = true
        }
        ToolButton {
            text: "?"
            onClicked: Ui.shortcutsOpen = true
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Keyboard shortcuts (?)")
        }
    }
}
