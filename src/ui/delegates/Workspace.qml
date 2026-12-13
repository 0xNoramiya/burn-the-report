// SPDX-License-Identifier: MIT
// Workspace(viewer, report, strip?, rail?): the viewer large, the cards in a rail to its right, the
// series strip and the collapsible report pane under the viewer. Fills the renderer.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenUI
import BurnTheReport

Item {
    id: root
    property var node
    property var props
    property var ui
    implicitWidth: 1200
    implicitHeight: ui && ui.renderer ? ui.renderer.height : 800

    SplitView {
        anchors.fill: parent
        orientation: Qt.Horizontal
        handle: Rectangle {
            implicitWidth: 1
            color: SplitHandle.hovered || SplitHandle.pressed ? Look.accent : Look.border
        }

        Item {
            id: viewerColumn
            SplitView.fillWidth: true
            SplitView.minimumWidth: 420
            ColumnLayout {
                anchors.fill: parent
                spacing: 0
                RenderNode {
                    objectName: "viewerNode"
                    node: root.props.viewer ?? null
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                }
                RenderNode {
                    node: root.props.strip ?? null
                    visible: node !== null
                    Layout.fillWidth: true
                    Layout.preferredHeight: 96
                }
                Item {
                    id: reportBox
                    Layout.fillWidth: true
                    Layout.preferredHeight: Ui.reportVisible ? Math.min(260, viewerColumn.height * 0.34) : 0
                    clip: true
                    Behavior on Layout.preferredHeight { NumberAnimation { duration: Look.medium; easing.type: Easing.OutCubic } }
                    Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Look.border; z: 2 }
                    RenderNode {
                        anchors.fill: parent
                        node: root.props.report ?? null
                    }
                }
            }
        }

        Rectangle {
            id: rail
            objectName: "rail"
            SplitView.preferredWidth: 400
            SplitView.minimumWidth: 330
            color: Look.panel

            ScrollView {
                id: scroller
                anchors.fill: parent
                contentWidth: availableWidth
                clip: true
                ColumnLayout {
                    width: scroller.availableWidth
                    spacing: 18
                    Item { Layout.preferredHeight: 2 }
                    Repeater {
                        model: NodeModel.of(root.props.rail)
                        delegate: RenderNode {
                            required property var model
                            node: model.node !== undefined ? model.node : (model.modelData ?? null)
                            Layout.fillWidth: true
                            Layout.leftMargin: 14
                            Layout.rightMargin: 14
                        }
                    }
                    // While the stream runs: placeholders where the next cards will land.
                    Repeater {
                        model: App.streaming ? 3 : 0
                        delegate: Skeleton {
                            Layout.fillWidth: true
                            Layout.leftMargin: 14
                            Layout.rightMargin: 14
                        }
                    }
                    RailEmpty {
                        visible: !App.streaming && !App.hasCards
                        Layout.fillWidth: true
                        Layout.leftMargin: 14
                        Layout.rightMargin: 14
                    }
                    Item { Layout.preferredHeight: 18 }
                }
            }
        }
    }
}
