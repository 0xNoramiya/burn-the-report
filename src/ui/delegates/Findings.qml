// SPDX-License-Identifier: MIT
// Findings(items): the Findings sentences as cards, in report order.
import QtQuick
import BurnTheReport

CardGroup {
    property var node
    property var props
    property var ui
    title: qsTr("Findings")
    items: props.items
}
