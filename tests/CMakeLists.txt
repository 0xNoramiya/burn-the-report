# SPDX-License-Identifier: MIT
function(btr_test name)
  qt_add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE ${ARGN} Qt6::Test)
  btr_warnings(${name})
  add_test(NAME ${name} COMMAND ${name})
  set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

btr_test(tst_report btr_core)
btr_test(tst_guard btr_core)
btr_test(tst_redact btr_core)

if(BTR_WITH_DICOM)
  btr_test(tst_study btr_dicom Qt6::CorePrivate)
  target_compile_definitions(tst_study PRIVATE BTR_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
endif()

if(BTR_BUILD_APP)
  btr_test(tst_openui btr_openui openui::qtplugin)
  btr_test(tst_redteam btr_openui openui::qtplugin)
  btr_test(tst_viewer btr_viewer)
  btr_test(tst_ingest btr_ingest btr_core Qt6::Gui)
  btr_test(tst_app btr_app btr_appplugin openui::qtplugin Qt6::Quick Qt6::QuickControls2 Qt6::Network)
  target_compile_definitions(tst_app PRIVATE BTR_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  set_tests_properties(tst_app PROPERTIES TIMEOUT 300)
  # The demo video's script at 1, 10 and 60 fps, run by the app itself.
  btr_test(tst_capture Qt6::Core)
  target_compile_definitions(tst_capture PRIVATE BTR_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
                             BTR_APP="$<TARGET_FILE:burn-the-report>")
  add_dependencies(tst_capture burn-the-report)
  set_tests_properties(tst_capture PROPERTIES TIMEOUT 900)
endif()

find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME cq500_cases COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/test_cq500_cases.py)
endif()
