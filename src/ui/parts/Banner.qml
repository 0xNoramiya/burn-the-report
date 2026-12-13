// SPDX-License-Identifier: MIT
// Always on screen: not for clinical decision-making.
import QtQuick
import QtQuick.Layouts
import BurnTheReport

Rectangle {
    implicitHeight: 24
    color: Look.dark ? "#2A1F0C" : "#FFF3D6"
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Look.border }
    RowLayout {
        anchors.centerIn: parent
        spacing: 8
        Text {
            objectName: "safetyBanner"
            text: (App.demo ? qsTr("Demo with a synthetic phantom and a fictional report.") + "  " : "")
                  + qsTr("Not for clinical decision-making. The cards restate the radiologist's report; they add no interpretation.")
            color: Look.checking
            font.pixelSize: Look.fontSmall
            font.weight: Font.Medium
        }
    }
}
