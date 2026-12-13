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
                NumberAnimation {
                    id: scrollAnim
                    target: scroller.contentItem
                    property: "contentY"
                    duration: 420
                    easing.type: Easing.OutCubic
                }
                Connections {
                    target: Ui
                    function onReveal(item) {
                        const flick = scroller.contentItem
                        const y = item.mapToItem(flick.contentItem, 0, 0).y
                        const maxY = Math.max(0, flick.contentHeight - flick.height)
                        scrollAnim.to = Math.max(0, Math.min(maxY, y - 60))
                        scrollAnim.restart()
                    }
                }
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
                    // Patient view: the closing line is the app's, from the language pack, never the model's.
                    Rectangle {
                        objectName: "patientFooter"
                        readonly property alias text: footerText.text
                        visible: App.audience === "patient" && App.hasCards
                        Layout.fillWidth: true
                        Layout.leftMargin: 14
                        Layout.rightMargin: 14
                        implicitHeight: footerText.implicitHeight + 20
                        radius: Look.radius
                        color: Look.sunk
                        border.width: 1
                        border.color: Look.border
                        Text {
                            id: footerText
                            x: 12; y: 10
                            width: parent.width - 24
                            text: App.closingLine + " " + qsTr("These cards restate the radiologist's report in plain words; they are not a new reading of the images.")
                            color: Look.text
                            font.pixelSize: Look.fontBody
                            wrapMode: Text.Wrap
                            lineHeight: 1.2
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
