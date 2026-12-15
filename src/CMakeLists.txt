# SPDX-License-Identifier: MIT
# btr_core: language packs, the report model, redaction and the guard. Qt Core only.
qt_add_library(btr_core STATIC
  common/text.h common/text.cpp
  lang/languagepack.h lang/languagepack.cpp
  report/report.h report/report.cpp
  report/instructions.h report/instructions.cpp
  deid/redact.h deid/redact.cpp
  guard/guard.h guard/guard.cpp)
qt_add_resources(btr_core "btr_lang_packs" PREFIX "/btr/lang" BASE lang/packs FILES lang/packs/en.json)
target_include_directories(btr_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(btr_core PUBLIC Qt6::Core)
btr_warnings(btr_core)

if(BTR_WITH_DICOM)
  # btr_dicom: opening studies, decoding pixels, the series index, the phantom. No Qt Quick.
  qt_add_library(btr_dicom STATIC
    study/study.h study/study.cpp
    study/dicomutil.h study/dicomutil.cpp
    study/dicomcheck.h study/dicomcheck.cpp
    study/seriesindex.h study/seriesindex.cpp
    study/writer.h study/writer.cpp
    study/phantom.h study/phantom.cpp
    imaging/decode.h imaging/decode.cpp
    imaging/presets.h imaging/presets.cpp)
  target_link_libraries(btr_dicom PUBLIC btr_core Qt6::Gui PRIVATE Qt6::CorePrivate btr_gdcm gdcmzlib)
  # gdcm_zlib.h: the zlib GDCM bundles, for the deflated-data-set check in study/dicomcheck.cpp. Its
  # zlib.h includes "zconf.h", which GDCM generates into its build folder: without that folder here
  # a system zconf.h was used where there is one (Linux, macOS), and Windows has none.
  target_include_directories(btr_dicom SYSTEM PRIVATE ${gdcm_BINARY_DIR}/Utilities/gdcmzlib
                             ${gdcm_SOURCE_DIR}/Utilities ${gdcm_BINARY_DIR}/Utilities)
  btr_warnings(btr_dicom)
endif()

if(BTR_BUILD_APP)
  # btr_llm: the payload, the streaming client, recordings. No UI.
  qt_add_library(btr_llm STATIC
    llm/payload.h llm/payload.cpp
    llm/client.h llm/client.cpp
    llm/recording.h llm/recording.cpp)
  target_link_libraries(btr_llm PUBLIC btr_core Qt6::Network)
  btr_warnings(btr_llm)

  # btr_monid: looking a term up on Wikipedia and Google Scholar through Monid. No UI.
  qt_add_library(btr_monid STATIC monid/lookup.h monid/lookup.cpp)
  target_link_libraries(btr_monid PUBLIC btr_core Qt6::Network)
  btr_warnings(btr_monid)

  # btr_openui: the domain library, the guard over parsed programs, the shared session.
  qt_add_library(btr_openui STATIC
    openui/library.h openui/library.cpp
    openui/cards.h openui/cards.cpp
    openui/session.h openui/session.cpp)
  target_link_libraries(btr_openui PUBLIC btr_llm btr_dicom openui::qt Qt6::Qml)
  set(btr_demo_files report.txt)
  if(EXISTS ${CMAKE_SOURCE_DIR}/demo/phantom/stream.jsonl)
    list(APPEND btr_demo_files stream.jsonl)
  endif()
  file(GLOB btr_demo_followups RELATIVE ${CMAKE_SOURCE_DIR}/demo/phantom ${CMAKE_SOURCE_DIR}/demo/phantom/followups/*.jsonl)
  list(APPEND btr_demo_files ${btr_demo_followups})
  file(GLOB btr_demo_lookups RELATIVE ${CMAKE_SOURCE_DIR}/demo/phantom ${CMAKE_SOURCE_DIR}/demo/phantom/lookups/*.json)
  list(APPEND btr_demo_files ${btr_demo_lookups})
  list(TRANSFORM btr_demo_files PREPEND ${CMAKE_SOURCE_DIR}/demo/phantom/)
  qt_add_resources(btr_openui "btr_demo" PREFIX "/btr/demo" BASE ${CMAKE_SOURCE_DIR}/demo/phantom
    FILES ${btr_demo_files})
  btr_warnings(btr_openui)
endif()

if(BTR_BUILD_APP)
  # btr_ingest: report text from paste, .txt, PDF (text layer, then OCR) and photos (Tesseract).
  qt_add_library(btr_ingest STATIC report/ingest.h report/ingest.cpp)
  target_link_libraries(btr_ingest PUBLIC btr_core Qt6::Gui Qt6::Pdf)
  btr_warnings(btr_ingest)

  # btr_export: the PDF summary.
  qt_add_library(btr_export STATIC export/summary.h export/summary.cpp)
  target_link_libraries(btr_export PUBLIC btr_core Qt6::Gui)
  btr_warnings(btr_export)

  # btr_viewer: the BurnTheReport.Viewer QML module. Slices as float textures, windowed in the
  # fragment shader; the slice cache; the image provider for thumbnails.
  qt_add_library(btr_viewer STATIC)
  qt_add_qml_module(btr_viewer
    URI BurnTheReport.Viewer
    VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/BurnTheReport/Viewer
    SOURCES
      viewer/slicesource.h viewer/slicesource.cpp
      viewer/slicepane.h viewer/slicepane.cpp
      viewer/studyviewport.h viewer/studyviewport.cpp
      viewer/orientation.h viewer/orientation.cpp
      viewer/thumbnails.h viewer/thumbnails.cpp)
  qt_add_shaders(btr_viewer "btr_viewer_shaders"
    BATCHABLE
    PREFIX "/qt/qml/BurnTheReport/Viewer"
    BASE viewer
    FILES viewer/shaders/slice.vert viewer/shaders/slice.frag)
  # The generated type registrations include the headers by file name.
  target_include_directories(btr_viewer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/viewer)
  target_link_libraries(btr_viewer PUBLIC btr_dicom Qt6::Quick Qt6::Concurrent PRIVATE Qt6::GuiPrivate)
  btr_warnings(btr_viewer)

  add_subdirectory(ui)
endif()
