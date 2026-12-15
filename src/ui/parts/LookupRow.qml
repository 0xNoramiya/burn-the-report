// SPDX-License-Identifier: MIT
// Read more about a verified term: Wikipedia and Google Scholar, through Monid. Each button first
// shows the exact request (App.prepareLookup); what comes back is shown below, marked as not from the
// report and not checked by the guard.
import QtQuick
import QtQuick.Layouts
import BurnTheReport

ColumnLayout {
    id: row
    property string statementId
    property string term
    readonly property var wiki: App.lookups["wikipedia:" + term] ?? null
    readonly property var scholar: App.lookups["scholar:" + term] ?? null
    spacing: 8

    component LookupButton: Pill {
        id: button
        signal clicked
        property bool loading: false
        tone: Look.accent
        filled: hover.containsMouse
        opacity: enabled ? 1 : 0.5
        enabled: !App.streaming && !loading
        MouseArea {
            id: hover
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: button.clicked()
        }
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Look up %1 on %2").arg(row.term).arg(button.text)
    }

    RowLayout {
        spacing: 6
        Text { text: qsTr("Read more"); color: Look.textTertiary; font.pixelSize: Look.fontSmall; font.weight: Font.DemiBold }
        LookupButton {
            objectName: "lookupWikipedia_" + row.term
            text: "Wikipedia"
            loading: row.wiki !== null && row.wiki.state === "loading"
            onClicked: App.prepareLookup("wikipedia", row.statementId)
        }
        LookupButton {
            objectName: "lookupScholar_" + row.term
            text: "Google Scholar"
            loading: row.scholar !== null && row.scholar.state === "loading"
            onClicked: App.prepareLookup("scholar", row.statementId)
        }
        Text { text: qsTr("through Monid"); color: Look.textTertiary; font.pixelSize: Look.fontSmall }
    }
    LookupResult { Layout.fillWidth: true; visible: row.wiki !== null; result: row.wiki }
    LookupResult { Layout.fillWidth: true; visible: row.scholar !== null; result: row.scholar }
}
