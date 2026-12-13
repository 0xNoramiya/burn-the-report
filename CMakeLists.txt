# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.21)
project(burn-the-report VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

option(BTR_BUILD_APP "Build the app (needs openui-qt, GDCM, QtKeychain, Qt Quick and Qt Pdf)" ON)
option(BTR_BUILD_TESTS "Build the tests" ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core)
qt_standard_project_setup(REQUIRES 6.8)

include(cmake/Warnings.cmake)
if(BTR_BUILD_TESTS)
  enable_testing()
  find_package(Qt6 REQUIRED COMPONENTS Test)
endif()

add_subdirectory(src)
if(BTR_BUILD_TESTS)
  add_subdirectory(tests)
endif()
