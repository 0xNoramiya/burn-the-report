// SPDX-License-Identifier: MIT
// Impression(items): the Impression sentences as cards, first in the rail.
import QtQuick
import BurnTheReport

CardGroup {
    property var node
    property var props
    property var ui
    title: qsTr("Impression")
    items: props.items
}
