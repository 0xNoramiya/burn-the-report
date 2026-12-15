// SPDX-License-Identifier: MIT
// The window: top bar, the safety banner, and either the empty state or the workspace the model
// streams. Sheets for ingest, the guard, settings and shortcuts sit above it. Keys are handled here
// so they work wherever focus is, except while a sheet or a text field has it.
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import OpenUI
import BurnTheReport

ApplicationWindow {
    id: window
    objectName: "mainWindow"
    width: 1480
    height: 920
    minimumWidth: 1040
    minimumHeight: 640
    visible: true
    title: App.hasStudy ? qsTr("%1 - Burn the Report").arg(App.studyDescription) : qsTr("Burn the Report")
    color: Look.bg
    font.family: Look.sans
    font.pixelSize: Look.fontBody

    // The Controls draw with the theme's colours, not the system's.
    palette {
        window: Look.bg
        windowText: Look.text
        base: Look.sunk
        alternateBase: Look.raised
        text: Look.text
        button: Look.raised
        buttonText: Look.text
        brightText: Look.text
        highlight: Look.accent
        highlightedText: Look.accentText
        placeholderText: Look.textTertiary
        light: Look.raisedHover
        midlight: Look.border
        mid: Look.borderStrong
        dark: Look.sunk
        shadow: "#000000"
        toolTipBase: Look.raised
        toolTipText: Look.text
        link: Look.accent
        disabled.buttonText: Look.textTertiary
        disabled.windowText: Look.textTertiary
        disabled.text: Look.textTertiary
    }

    readonly property bool systemDark: Qt.styleHints.colorScheme !== Qt.ColorScheme.Light
    Binding {
        target: Look
        property: "dark"
        value: App.settings.theme === "dark" || (App.settings.theme === "system" && window.systemDark)
    }
    Binding { target: Theme; property: "mode"; value: Look.dark ? "dark" : "light" }

    // Keys that type into a field are the field's.
    readonly property bool typing: activeFocusItem !== null && activeFocusItem.hasOwnProperty("cursorPosition")
    readonly property bool sheetOpen: Ui.overlayOpen || App.ingestStep !== "" || pasteSheet.opened || App.lookupDraft.term !== undefined

    function exportPdf() {
        if (!App.hasCards || App.streaming) return
        exportDialog.selectedFile = "file://" + App.defaultExportPath()
        exportDialog.open()
    }

    Shortcut { sequence: "J"; enabled: !window.typing && !window.sheetOpen; onActivated: App.nextFinding(1) }
    Shortcut { sequence: "K"; enabled: !window.typing && !window.sheetOpen; onActivated: App.nextFinding(-1) }
    Shortcut { sequences: ["Down", "PgDown"]; enabled: !window.typing && !window.sheetOpen; onActivated: App.stepImage(1) }
    Shortcut { sequences: ["Up", "PgUp"]; enabled: !window.typing && !window.sheetOpen; onActivated: App.stepImage(-1) }
    Shortcut { sequence: "W"; enabled: !window.typing && !window.sheetOpen; onActivated: App.cycleWindow(1) }
    Shortcut { sequence: "Shift+W"; enabled: !window.typing && !window.sheetOpen; onActivated: App.cycleWindow(-1) }
    Shortcut { sequence: "1"; enabled: !window.typing && !window.sheetOpen; onActivated: App.setLayoutKey(1) }
    Shortcut { sequence: "2"; enabled: !window.typing && !window.sheetOpen; onActivated: App.setLayoutKey(2) }
    Shortcut { sequence: "3"; enabled: !window.typing && !window.sheetOpen; onActivated: App.setLayoutKey(3) }
    Shortcut { sequence: "4"; enabled: !window.typing && !window.sheetOpen; onActivated: App.setLayoutKey(4) }
    Shortcut { sequence: "/"; enabled: !window.typing && !window.sheetOpen && App.hasCards && !App.streaming; onActivated: Ui.askOpen = true }
    Shortcut { sequence: "R"; enabled: !window.typing && !window.sheetOpen; onActivated: Ui.reportVisible = !Ui.reportVisible }
    Shortcut { sequence: "P"; enabled: !window.typing && !window.sheetOpen && App.hasCards && !App.streaming; onActivated: App.togglePatientView() }
    Shortcut { sequence: "E"; enabled: !window.typing && !window.sheetOpen; onActivated: window.exportPdf() }
    Shortcut { sequences: ["?", "Shift+/", "F1"]; enabled: !window.typing; onActivated: Ui.shortcutsOpen = !Ui.shortcutsOpen }
    Shortcut { sequences: [StandardKey.Open]; onActivated: folderDialog.open() }
    Shortcut { sequences: [StandardKey.Paste]; enabled: !window.typing && !window.sheetOpen; onActivated: pasteSheet.open() }
    Shortcut { sequence: "Escape"; enabled: App.streaming; onActivated: App.cancelStream() }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        TopBar {
            Layout.fillWidth: true
            onOpenStudy: folderDialog.open()
            onAddReport: reportMenu.popup()
            onExportPdf: window.exportPdf()
        }
        Banner { Layout.fillWidth: true }
        ErrorBar { Layout.fillWidth: true }
        Rectangle {
            Layout.fillWidth: true
            visible: App.busy !== ""
            implicitHeight: visible ? 26 : 0
            color: Look.sunk
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 10
                BusyIndicator { implicitWidth: 18; implicitHeight: 18; running: parent.parent.visible }
                Text { text: App.busy; color: Look.textSecondary; font.pixelSize: Look.fontSmall }
                ProgressBar {
                    Layout.preferredWidth: 220
                    visible: App.studyProgress > 0 && App.studyProgress < 1
                    value: App.studyProgress
                }
                Item { Layout.fillWidth: true }
                Button { visible: App.streaming; text: qsTr("Stop"); flat: true; onClicked: App.cancelStream() }
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            EmptyState {
                anchors.fill: parent
                visible: !App.hasStudy && !App.hasReport
                onOpenFolder: folderDialog.open()
                onOpenArchive: archiveDialog.open()
                onPasteReport: pasteSheet.open()
                onOpenReportFile: reportDialog.open()
            }

            // One renderer for the whole session: the viewer inside it is never recreated while
            // the stream runs, because the program keeps its statement ids.
            Renderer {
                id: renderer
                objectName: "renderer"
                anchors.fill: parent
                visible: App.hasStudy || App.hasReport
                library: App.library
                previousProgram: App.previousProgram
                response: App.response
                isStreaming: App.streaming
                toolProvider: App.tools
                onAction: event => App.handleAction(event)
                onRendered: if (Ui.focusStatement !== "") Qt.callLater(() => Ui.focusSerial++)
                Component.onCompleted: App.renderer = renderer
            }
        }
    }

    Toast {
        id: toast
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 26
        z: 10
    }
    Connections {
        target: App
        function onNoticeChanged() { if (App.notice !== "") toast.show(App.notice) }
        // The card may not exist until the renderer's next pass: asked again after each render
        // until a card takes it.
        function onFocusRequested(statementId) {
            Ui.focusStatement = statementId
            Ui.focusSerial++
        }
        function onCardActivated(statementId, sentenceId) {
            Ui.pulseSentence = sentenceId
            Ui.pulseSerial++
            if (sentenceId !== "" && !Ui.reportVisible) Ui.reportVisible = true
        }
    }
    Connections {
        target: Ui
        function onAddReportRequested() { reportMenu.popup() }
    }

    Menu {
        id: reportMenu
        MenuItem { text: qsTr("Paste the report"); onTriggered: pasteSheet.open() }
        MenuItem { text: qsTr("Open a text file or PDF"); onTriggered: reportDialog.open() }
        MenuItem { text: qsTr("Open a photo of it"); onTriggered: photoDialog.open() }
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("Open the study folder or disc")
        onAccepted: App.openStudy(selectedFolder.toString())
    }
    FileDialog {
        id: archiveDialog
        title: qsTr("Open a zip of the study, or its DICOMDIR")
        nameFilters: [qsTr("Studies (*.zip DICOMDIR)"), qsTr("All files (*)")]
        onAccepted: App.openStudy(selectedFile.toString())
    }
    FileDialog {
        id: reportDialog
        title: qsTr("Open the report")
        nameFilters: [qsTr("Reports (*.txt *.md *.pdf)"), qsTr("Photos (*.png *.jpg *.jpeg *.tif *.tiff *.bmp *.webp)"), qsTr("All files (*)")]
        onAccepted: App.openReport(selectedFile.toString())
    }
    FileDialog {
        id: photoDialog
        title: qsTr("Open a photo of the report")
        nameFilters: [qsTr("Photos (*.png *.jpg *.jpeg *.tif *.tiff *.bmp *.webp)")]
        onAccepted: App.openReport(selectedFile.toString())
    }
    FileDialog {
        id: exportDialog
        title: qsTr("Export the summary")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "pdf"
        nameFilters: [qsTr("PDF (*.pdf)")]
        onAccepted: App.exportSummary(selectedFile.toString())
    }

    PasteSheet { id: pasteSheet }
    TranscriptionSheet { visible: App.ingestStep === "transcription"; onClosed: if (App.ingestStep === "transcription") App.cancelIngest() }
    RedactionSheet { visible: App.ingestStep === "redaction"; onClosed: if (App.ingestStep === "redaction") App.cancelIngest() }
    PayloadSheet { visible: App.ingestStep === "inspect"; onClosed: if (App.ingestStep === "inspect") App.cancelIngest() }
    GuardSheet { visible: Ui.guardSheetOpen; onClosed: Ui.guardSheetOpen = false }
    SettingsSheet { visible: Ui.settingsOpen; onClosed: Ui.settingsOpen = false }
    LookupSheet { visible: App.lookupDraft.term !== undefined; onClosed: App.cancelLookup() }
    ShortcutSheet { visible: Ui.shortcutsOpen; onClosed: Ui.shortcutsOpen = false }
    AboutSheet { visible: Ui.aboutOpen; onClosed: Ui.aboutOpen = false }
    AskBar { visible: Ui.askOpen; onClosed: Ui.askOpen = false }
}
