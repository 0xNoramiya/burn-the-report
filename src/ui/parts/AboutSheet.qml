// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BurnTheReport

Sheet {
    title: qsTr("Burn the Report %1").arg(App.version)
    subtitle: qsTr("A radiology report becomes a live map of the study. Built on openui-qt.")
    width: Math.min(parent ? parent.width - 80 : 640, 640)
    height: Math.min(parent ? parent.height - 80 : 560, 560)
    ScrollView {
        anchors.fill: parent
        Text {
            width: parent.width
            wrapMode: Text.Wrap
            color: Look.text
            font.pixelSize: Look.fontBody
            lineHeight: 1.25
            textFormat: Text.StyledText
            text: qsTr("Not for clinical decision-making. The app reads the report, never the images: every card restates a sentence of the radiologist's report and is checked against it.") + "<br><br>"
                + qsTr("The demo study is a synthetic phantom and its report is fictional.") + "<br><br>"
                + qsTr("CQ500 (when you fetch it): head CT scans and reads by Chilamkurthy et al., Qure.ai, \"Deep learning algorithms for detection of critical findings in head CT scans\", The Lancet, 2018. CC BY-NC-SA 4.0 with the dataset's terms of use; not redistributed with this app.") + "<br><br>"
                + qsTr("Third-party software: Qt (LGPLv3), openui-qt (MIT), GDCM (BSD), QtKeychain (BSD), Tesseract (Apache 2.0, when installed). Full list in THIRD_PARTY.md.")
        }
    }
    actions: [ Item { Layout.fillWidth: true }, Button { text: qsTr("Close"); onClicked: Ui.aboutOpen = false } ]
}
