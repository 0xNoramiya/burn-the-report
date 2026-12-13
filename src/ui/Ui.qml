// SPDX-License-Identifier: MIT
// Interface state that is not the program's: panes shown, sheets open.
pragma Singleton
import QtQuick

QtObject {
    property bool reportVisible: true
    property bool guardSheetOpen: false
    property bool shortcutsOpen: false
    property bool settingsOpen: false
    property bool askOpen: false
    property bool aboutOpen: false
    /// A sentence to pulse in the report pane (set on card activation).
    property string pulseSentence: ""
    property int pulseSerial: 0
    /// A card to bring into view and flash (after a follow-up).
    property string focusStatement: ""
    property int focusSerial: 0
    signal reveal(Item item)
    signal addReportRequested()
    signal exportRequested()
    readonly property bool overlayOpen: guardSheetOpen || shortcutsOpen || settingsOpen || askOpen || aboutOpen
}
