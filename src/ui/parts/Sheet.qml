// SPDX-License-Identifier: MIT
// A modal panel with a title, a body and actions.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BurnTheReport

Popup {
    id: sheet
    property string title
    property string subtitle
    property string step: ""
    default property alias body: bodyBox.data
    property alias actions: actionRow.data
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(parent ? parent.width - 80 : 900, 980)
    height: Math.min(parent ? parent.height - 80 : 700, 820)
    modal: true
    focus: true
    padding: 0
    closePolicy: Popup.CloseOnEscape
    Overlay.modal: Rectangle { color: Look.scrim }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Look.medium; easing.type: Easing.OutCubic } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Look.fast } }
    background: Rectangle { radius: 12; color: Look.panel; border.width: 1; border.color: Look.borderStrong }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: 22
            Layout.bottomMargin: 12
            spacing: 4
            Text { visible: sheet.step !== ""; text: sheet.step; color: Look.accent; font.pixelSize: Look.fontSmall; font.weight: Font.Bold; font.capitalization: Font.AllUppercase; font.letterSpacing: 0.8 }
            Text { text: sheet.title; color: Look.text; font.pixelSize: Look.fontHeading + 2; font.weight: Font.DemiBold; Layout.fillWidth: true; wrapMode: Text.Wrap }
            Text { visible: sheet.subtitle !== ""; text: sheet.subtitle; color: Look.textSecondary; font.pixelSize: Look.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; lineHeight: 1.2 }
        }
        Item {
            id: bodyBox
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 22
            Layout.rightMargin: 22
        }
        Rectangle { Layout.fillWidth: true; height: 1; color: Look.border; Layout.topMargin: 14 }
        RowLayout {
            id: actionRow
            Layout.fillWidth: true
            Layout.margins: 14
            Layout.leftMargin: 22
            Layout.rightMargin: 22
            spacing: 10
        }
    }
}
