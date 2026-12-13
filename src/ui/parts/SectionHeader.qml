// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import BurnTheReport

RowLayout {
    property alias text: title.text
    property string detail: ""
    spacing: 8
    Text {
        id: title
        color: Look.textSecondary
        font.pixelSize: Look.fontSmall
        font.weight: Font.Bold
        font.letterSpacing: 0.8
        font.capitalization: Font.AllUppercase
    }
    Text {
        text: parent.detail
        visible: text !== ""
        color: Look.textTertiary
        font.pixelSize: Look.fontSmall
    }
    Rectangle { Layout.fillWidth: true; height: 1; color: Look.border }
}
