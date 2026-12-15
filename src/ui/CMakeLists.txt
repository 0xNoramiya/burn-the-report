# SPDX-License-Identifier: MIT
# btr_app: the BurnTheReport QML module. The controller (the App singleton), settings, the network
# guard, the window, its parts, and the delegates the OpenUI library points at
# (qrc:/qt/qml/BurnTheReport/delegates/<Component>.qml).
set(btr_delegates
  delegates/Workspace.qml delegates/StudyViewport.qml delegates/ReportPane.qml delegates/SeriesStrip.qml
  delegates/Impression.qml delegates/Findings.qml delegates/Negatives.qml delegates/FindingCard.qml
  delegates/NegativeChip.qml delegates/Recommendation.qml delegates/Note.qml delegates/Term.qml
  delegates/Explainer.qml delegates/PinPrompt.qml)
set(btr_parts
  parts/AboutSheet.qml parts/AskBar.qml parts/Banner.qml parts/CardFrame.qml parts/CardGroup.qml
  parts/EmptyState.qml parts/ErrorBar.qml parts/GuardChip.qml parts/GuardSheet.qml parts/LookupResult.qml parts/LookupRow.qml parts/LookupSheet.qml parts/PaneOverlay.qml
  parts/PasteSheet.qml parts/PayloadSheet.qml parts/Pill.qml parts/Problems.qml parts/RailEmpty.qml
  parts/RedactionSheet.qml parts/SectionHeader.qml parts/Segmented.qml parts/CheckGlyph.qml parts/SentenceTag.qml parts/SettingsSheet.qml
  parts/Sheet.qml parts/ShortcutSheet.qml parts/Skeleton.qml parts/StatusMark.qml parts/Toast.qml
  parts/TopBar.qml parts/TranscriptionSheet.qml)
# Delegates are loaded by URL, not by type name (StudyViewport.qml would shadow the C++ item).
set_source_files_properties(${btr_delegates} PROPERTIES QT_QML_SKIP_QMLDIR_ENTRY TRUE)
set_source_files_properties(Look.qml Ui.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_library(btr_app STATIC)
qt_add_qml_module(btr_app
  URI BurnTheReport
  VERSION 1.0
  OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/BurnTheReport
  DEPENDENCIES BurnTheReport.Viewer OpenUI QtQuick
  SOURCES
    ../app/controller.h ../app/controller.cpp
    ../app/settings.h ../app/settings.cpp
    ../app/networkguard.h ../app/networkguard.cpp
  QML_FILES Main.qml Look.qml Ui.qml ${btr_parts} ${btr_delegates})
# IBM Plex Sans and Mono (SIL OFL 1.1, fonts/OFL.txt): the same type on every OS and in the video.
file(GLOB btr_font_files RELATIVE ${CMAKE_SOURCE_DIR}/fonts ${CMAKE_SOURCE_DIR}/fonts/*.ttf)
list(TRANSFORM btr_font_files PREPEND ${CMAKE_SOURCE_DIR}/fonts/)
qt_add_resources(btr_app "btr_fonts" PREFIX "/btr/fonts" BASE ${CMAKE_SOURCE_DIR}/fonts FILES ${btr_font_files})
target_include_directories(btr_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../app)
target_link_libraries(btr_app PUBLIC btr_openui btr_monid btr_viewer btr_viewerplugin btr_ingest btr_export qt6keychain
  openui::qt Qt6::Quick Qt6::QuickControls2 Qt6::Network Qt6::Concurrent)
btr_warnings(btr_app)

qt_add_executable(burn-the-report ../app/main.cpp ../app/capture.h ../app/capture.cpp ../app/bench.h ../app/bench.cpp)
target_compile_definitions(burn-the-report PRIVATE BTR_VERSION="${PROJECT_VERSION}")
target_link_libraries(burn-the-report PRIVATE btr_app btr_appplugin openui::qtplugin Qt6::Quick Qt6::QuickControls2)
set_target_properties(burn-the-report PROPERTIES MACOSX_BUNDLE TRUE WIN32_EXECUTABLE TRUE)
btr_warnings(burn-the-report)
install(TARGETS burn-the-report BUNDLE DESTINATION . RUNTIME DESTINATION bin)

# The interface is English and translatable: every string on screen goes through qsTr, tr or
# QCoreApplication::translate. `cmake --build build --target update_translations` refreshes the
# .ts files from the sources; each translation is compiled into the app under :/i18n, where main.cpp
# loads the one for the user's locale. The report-language rules are not here: they are language
# packs (src/lang/packs).
qt_add_translations(TARGETS burn-the-report
  SOURCE_TARGETS burn-the-report btr_app btr_core btr_dicom btr_llm btr_monid btr_openui btr_ingest btr_export btr_viewer
  TS_FILES ${CMAKE_SOURCE_DIR}/i18n/burn-the-report_en.ts
  RESOURCE_PREFIX /i18n
  LUPDATE_OPTIONS -no-obsolete -locations none)
