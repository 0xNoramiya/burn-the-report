// SPDX-License-Identifier: MIT
// A heading and the group's cards, one under the other.
import QtQuick
import QtQuick.Layouts
import OpenUI
import BurnTheReport

ColumnLayout {
    id: group
    property alias title: header.text
    property string detail: ""
    property var items
    spacing: 8
    SectionHeader { id: header; detail: group.detail; Layout.fillWidth: true }
    Repeater {
        model: NodeModel.of(group.items)
        delegate: RenderNode {
            required property var model
            node: model.node !== undefined ? model.node : (model.modelData ?? null)
            Layout.fillWidth: true
        }
    }
}
