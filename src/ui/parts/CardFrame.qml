// SPDX-License-Identifier: MIT
// The frame every report card shares: its guard status, the "not in report" state, the active
// state when its sentence is the one shown, hover and keyboard focus.
import QtQuick
import BurnTheReport

Rectangle {
    id: frame
    property var node
    readonly property string statementId: node ? node.statementId : ""
    readonly property var verdict: App.verdicts[statementId] ?? null
    readonly property string status: verdict ? verdict.state : "checking"
    readonly property var problems: verdict ? verdict.problems : []
    property string sentence: ""
    property bool clickable: true
    readonly property bool isActive: sentence !== "" && App.activeSentence === sentence
    readonly property bool failed: status === "failed"
    default property alias content: inner.data
    property alias contentItem: inner
    property int padding: 12
    signal clicked()

    implicitHeight: inner.implicitHeight + 2 * padding
    radius: Look.radius
    color: failed ? Look.failedBg : isActive ? Look.active : mouse.containsMouse && clickable ? Look.raisedHover : Look.raised
    border.width: failed ? 1.5 : 1
    border.color: failed ? Look.failed : isActive ? Look.accent : activeFocus ? Look.accent : Look.border
    Behavior on color { ColorAnimation { duration: Look.fast } }
    activeFocusOnTab: clickable
    Accessible.role: Accessible.Button
    Keys.onReturnPressed: frame.clicked()
    Keys.onSpacePressed: frame.clicked()

    // Landing: a card fades and settles into the place its skeleton held.
    opacity: 0
    transform: Translate { id: slide; y: 6 }
    Component.onCompleted: landing.start()
    ParallelAnimation {
        id: landing
        NumberAnimation { target: frame; property: "opacity"; to: 1; duration: Look.medium; easing.type: Easing.OutCubic }
        NumberAnimation { target: slide; property: "y"; to: 0; duration: Look.medium; easing.type: Easing.OutCubic }
    }

    // Brought into view after a follow-up changed it.
    Rectangle {
        id: flash
        anchors.fill: parent
        radius: parent.radius
        color: "transparent"
        border.width: 2
        border.color: frame.failed ? Look.failed : Look.accent
        opacity: 0
        SequentialAnimation {
            id: flashAnim
            NumberAnimation { target: flash; property: "opacity"; to: 1; duration: 160 }
            PauseAnimation { duration: 500 }
            NumberAnimation { target: flash; property: "opacity"; to: 0; duration: 900; easing.type: Easing.OutCubic }
        }
    }
    Connections {
        target: Ui
        function onFocusSerialChanged() {
            if (Ui.focusStatement !== "" && Ui.focusStatement === frame.statementId) {
                Ui.focusStatement = ""
                // After this frame's layout, so the card's position is final.
                Qt.callLater(() => Ui.reveal(frame))
                flashAnim.restart()
            }
        }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        enabled: frame.clickable
        cursorShape: frame.clickable ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: { frame.forceActiveFocus(); frame.clicked() }
    }
    Item {
        id: inner
        x: frame.padding; y: frame.padding
        width: frame.width - 2 * frame.padding
        implicitHeight: childrenRect.height
    }
}
