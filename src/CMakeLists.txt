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
