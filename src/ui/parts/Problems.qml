// SPDX-License-Identifier: MIT
// Why a card failed, in the guard's words.
import QtQuick
import QtQuick.Layouts
import BurnTheReport

ColumnLayout {
    property var problems: []
    spacing: 3
    visible: problems.length > 0
    RowLayout {
        spacing: 6
        StatusMark { state: "failed"; showText: true }
    }
    Repeater {
        model: parent.problems
        delegate: Text {
            required property var modelData
            Layout.fillWidth: true
            text: modelData.message
            color: Look.failed
            font.pixelSize: Look.fontSmall
            wrapMode: Text.Wrap
        }
    }
}
