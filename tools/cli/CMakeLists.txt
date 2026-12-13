# SPDX-License-Identifier: MIT
qt_add_executable(btr-cli main.cpp)
target_link_libraries(btr-cli PRIVATE btr_openui openui::qtplugin Qt6::Gui)
btr_warnings(btr-cli)
