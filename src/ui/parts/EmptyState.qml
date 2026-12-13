// SPDX-License-Identifier: MIT
// Nothing open yet: the two things to bring, and the demo.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BurnTheReport

Rectangle {
    id: root
    signal openFolder()
    signal openArchive()
    signal pasteReport()
    signal openReportFile()
    color: Look.bg

    component Zone: Rectangle {
        id: zone
        property string title
        property string body
        property string glyph
        default property alias actions: actionRow.data
        Layout.preferredWidth: 380
        Layout.preferredHeight: 250
        radius: 12
        color: Look.panel
        border.width: 1.5
        border.color: Look.border
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 26
            spacing: 12
            Text { text: zone.glyph; color: Look.textTertiary; font.pixelSize: 30 }
            Text { text: zone.title; color: Look.text; font.pixelSize: Look.fontHeading; font.weight: Font.DemiBold; Layout.fillWidth: true; wrapMode: Text.Wrap }
            Text { text: zone.body; color: Look.textSecondary; font.pixelSize: Look.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; lineHeight: 1.2 }
            Item { Layout.fillHeight: true }
            RowLayout { id: actionRow; spacing: 8 }
        }
    }

    ColumnLayout {
        anchors.centerIn: parent
        spacing: 28
        Column {
            Layout.alignment: Qt.AlignHCenter
            spacing: 8
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Nothing added. Nothing flipped. Nothing dropped.")
                color: Look.text
                font.pixelSize: 24
                font.weight: Font.DemiBold
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("The report becomes a map of the study: every finding a card tied to its sentence, every card checked.")
                color: Look.textSecondary
                font.pixelSize: Look.fontBody + 1
            }
        }
        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: 20
            Zone {
                glyph: "◎"
                title: qsTr("Insert a CD or open a folder")
                body: qsTr("A disc, a downloaded folder, its DICOMDIR or a zip. The images are read here and never leave this computer.")
                Button { text: qsTr("Open folder"); highlighted: true; onClicked: root.openFolder() }
                Button { text: qsTr("Zip or DICOMDIR"); flat: true; onClicked: root.openArchive() }
            }
            Zone {
                glyph: "≣"
                title: qsTr("Add the report: paste, open a PDF, or photograph it")
                body: qsTr("Names, numbers and dates are found and shown to you before anything is sent, and you see the exact request.")
                Button { text: qsTr("Paste"); highlighted: true; onClicked: root.pasteReport() }
                Button { text: qsTr("Open file"); flat: true; onClicked: root.openReportFile() }
            }
        }
        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: 10
            Text { text: qsTr("No disc at hand?"); color: Look.textSecondary; font.pixelSize: Look.fontBody }
            Button { objectName: "tryDemo"; text: qsTr("Try the demo"); flat: true; onClicked: App.openDemo() }
            Text { text: qsTr("A synthetic head CT and a fictional report. No key, no network."); color: Look.textTertiary; font.pixelSize: Look.fontSmall }
        }
    }
    DropArea {
        anchors.fill: parent
        onDropped: drop => {
            if (!drop.hasUrls) return
            const url = drop.urls[0].toString()
            if (/\.(txt|md|pdf|png|jpe?g|tiff?|bmp|webp)$/i.test(url)) App.openReport(url)
            else App.openStudy(url)
        }
    }
}
