# SPDX-License-Identifier: MIT
qt_add_executable(btr-phantom main.cpp)
target_link_libraries(btr-phantom PRIVATE btr_dicom)
btr_warnings(btr-phantom)
