# SPDX-License-Identifier: MIT
# btr_core: language packs, the report model, redaction and the guard. Qt Core only.
qt_add_library(btr_core STATIC
  common/text.h common/text.cpp
  lang/languagepack.h lang/languagepack.cpp
  report/report.h report/report.cpp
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
    study/seriesindex.h study/seriesindex.cpp
    study/writer.h study/writer.cpp
    study/phantom.h study/phantom.cpp
    imaging/decode.h imaging/decode.cpp)
  target_link_libraries(btr_dicom PUBLIC btr_core Qt6::Gui PRIVATE Qt6::CorePrivate btr_gdcm)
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

  # btr_openui: the domain library, the guard over parsed programs, the shared session.
  qt_add_library(btr_openui STATIC
    openui/presets.h openui/presets.cpp
    openui/library.h openui/library.cpp
    openui/cards.h openui/cards.cpp
    openui/session.h openui/session.cpp)
  target_link_libraries(btr_openui PUBLIC btr_llm btr_dicom openui::qt Qt6::Qml)
  set(btr_demo_files report.txt)
  if(EXISTS ${CMAKE_SOURCE_DIR}/demo/phantom/stream.jsonl)
    list(APPEND btr_demo_files stream.jsonl)
  endif()
  list(TRANSFORM btr_demo_files PREPEND ${CMAKE_SOURCE_DIR}/demo/phantom/)
  qt_add_resources(btr_openui "btr_demo" PREFIX "/btr/demo" BASE ${CMAKE_SOURCE_DIR}/demo/phantom
    FILES ${btr_demo_files})
  btr_warnings(btr_openui)
endif()
