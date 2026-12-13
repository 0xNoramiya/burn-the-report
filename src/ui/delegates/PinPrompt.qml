// SPDX-License-Identifier: MIT
// PinPrompt(cardId): the report locates a finding only in words. "Show me where" saves the image the
// reader is looking at as that card's location, next to the study and never inside it.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BurnTheReport

Rectangle {
    id: root
    property var node
    property var props
    property var ui
    readonly property var pin: App.pins[props.cardId ?? ""] ?? null
    readonly property var verdict: App.verdicts[node ? node.statementId : ""] ?? null
    visible: verdict === null || verdict.state !== "failed"
    implicitHeight: visible ? row.implicitHeight + 14 : 0
    radius: Look.radiusSmall
    color: "transparent"
    border.width: 1
    border.color: Look.border
    // Dashed look: the location is the reader's, not the report's.
    RowLayout {
        id: row
        x: 10; y: 7
        width: parent.width - 20
        spacing: 8
        Text {
            Layout.fillWidth: true
            text: root.pin ? qsTr("You located this at Se %1 · Im %2").arg(root.pin.series).arg(root.pin.image)
                           : qsTr("The report gives no image. Scroll to it, then save where it is.")
            color: Look.textSecondary
            font.pixelSize: Look.fontSmall + 1
            wrapMode: Text.Wrap
        }
        Button {
            objectName: "showMeWhere"
            text: root.pin ? qsTr("Move here") : qsTr("Show me where")
            enabled: App.hasStudy
            flat: true
            onClicked: App.pinCard(root.props.cardId)
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Saves Se %1 · Im %2, the image on screen").arg(App.series).arg(App.image)
        }
        Button {
            visible: root.pin !== null
            text: qsTr("Clear")
            flat: true
            onClicked: App.unpinCard(root.props.cardId)
        }
    }
}
