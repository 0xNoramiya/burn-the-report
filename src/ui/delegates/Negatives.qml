// SPDX-License-Identifier: MIT
// Negatives(items): every pertinent negative together, quiet, as chips.
import QtQuick
import QtQuick.Layouts
import OpenUI
import BurnTheReport

ColumnLayout {
    id: root
    property var node
    property var props
    property var ui
    spacing: 8
    SectionHeader { text: qsTr("Pertinent negatives"); Layout.fillWidth: true }
    Flow {
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: NodeModel.of(root.props.items)
            delegate: RenderNode {
                required property var model
                node: model.node !== undefined ? model.node : (model.modelData ?? null)
                // Chips flow; anything else (an Explainer for a negative) takes the whole row.
                readonly property string kind: node?.typeName ?? ""
                width: kind !== "" && kind !== "NegativeChip" && parent ? parent.width : implicitWidth
            }
        }
    }
}
