# SPDX-License-Identifier: MIT
# Two fuzz targets, each built two ways:
#  - fuzz_<t>_run: a deterministic mutation driver (driver.cpp). Built with the tests on every
#    compiler; ctest runs it, so every CI runner fuzzes a little on every push.
#  - fuzz_<t>: a libFuzzer target, with -DBTR_FUZZ=ON and clang. Run, for example:
#      build/fuzz/fuzz_report fuzz/corpus/report -max_total_time=600
#      build/fuzz/fuzz_dicom_run --phantom --write-seeds /tmp/dicom-seeds
#      build/fuzz/fuzz_dicom /tmp/dicom-seeds -max_total_time=600
set(_report_libs btr_llm btr_ingest)
set(_dicom_libs btr_dicom)

foreach(t report dicom)
  qt_add_executable(fuzz_${t}_run driver.cpp fuzz_${t}.cpp)
  target_link_libraries(fuzz_${t}_run PRIVATE ${_${t}_libs})
  btr_warnings(fuzz_${t}_run)
endforeach()
target_compile_definitions(fuzz_dicom_run PRIVATE BTR_FUZZ_PHANTOM)

add_test(NAME fuzz_report COMMAND fuzz_report_run --runs 20000 ${CMAKE_CURRENT_SOURCE_DIR}/corpus/report)
add_test(NAME fuzz_dicom COMMAND fuzz_dicom_run --runs 600 --phantom ${CMAKE_CURRENT_SOURCE_DIR}/corpus/dicom-regressions)
set_tests_properties(fuzz_report fuzz_dicom PROPERTIES TIMEOUT 600 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

if(BTR_FUZZ)
  foreach(t report dicom)
    add_executable(fuzz_${t} fuzz_${t}.cpp)
    target_link_libraries(fuzz_${t} PRIVATE ${_${t}_libs})
    target_compile_options(fuzz_${t} PRIVATE -fsanitize=fuzzer)
    target_link_options(fuzz_${t} PRIVATE -fsanitize=fuzzer)
  endforeach()
endif()
