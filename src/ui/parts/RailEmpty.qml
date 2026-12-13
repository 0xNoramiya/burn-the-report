// SPDX-License-Identifier: MIT
// The rail before any card: what to do next.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BurnTheReport

ColumnLayout {
    spacing: 10
    Item { Layout.preferredHeight: 24 }
    Text {
        Layout.fillWidth: true
        text: App.hasReport ? qsTr("The report is ready to send") : qsTr("Cards appear here once the report is read")
        color: Look.text
        font.pixelSize: Look.fontTitle
        font.weight: Font.DemiBold
        wrapMode: Text.Wrap
    }
    Text {
        Layout.fillWidth: true
        text: App.hasReport
              ? qsTr("Check what leaves this computer, then send. Every card that comes back is checked against the report.")
              : qsTr("Add the report: paste, open a PDF, or photograph it. The images never leave this computer.")
        color: Look.textSecondary
        font.pixelSize: Look.fontBody
        wrapMode: Text.Wrap
        lineHeight: 1.2
    }
    Button {
        text: App.hasReport ? qsTr("Review and send") : qsTr("Add the report")
        highlighted: true
        onClicked: App.hasReport ? App.confirmRedaction() : Ui.addReportRequested()
    }
}
