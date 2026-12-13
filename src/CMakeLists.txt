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
