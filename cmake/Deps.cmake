# SPDX-License-Identifier: MIT
# The app's dependencies, all pinned: openui-qt (the renderer), QtKeychain (the API key).
include(FetchContent)

FetchContent_Declare(openui_qt GIT_REPOSITORY https://github.com/0xNoramiya/openui-qt.git GIT_TAG v0.1.2
                     GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(openui_qt)

# QtKeychain: macOS Keychain, Windows Credential Store, and the Secret Service on Linux (libsecret
# when it is found at build time, else KWallet over D-Bus).
set(BUILD_WITH_QT6 ON CACHE BOOL "" FORCE)
set(BUILD_TEST_APPLICATION OFF CACHE BOOL "" FORCE)
set(BUILD_TRANSLATIONS OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF)
find_program(BTR_PKG_CONFIG pkg-config)
if(UNIX AND NOT APPLE AND NOT BTR_PKG_CONFIG)
  # libsecret is found through pkg-config. Without it the Secret Service is reached through KWallet's
  # D-Bus interface only; the app never falls back to a plain-text file (QKeychain::isAvailable).
  message(STATUS "burn-the-report: pkg-config not found, building QtKeychain without libsecret")
  set(LIBSECRET_SUPPORT OFF CACHE BOOL "" FORCE)
elseif(UNIX AND NOT APPLE)
  set(LIBSECRET_SUPPORT ON CACHE BOOL "" FORCE)
endif()
FetchContent_Declare(qtkeychain GIT_REPOSITORY https://github.com/frankosterfeld/qtkeychain.git GIT_TAG 0.18.0
                     GIT_SHALLOW TRUE SYSTEM EXCLUDE_FROM_ALL)
# Its own autotest needs a desktop keyring session; it is QtKeychain's test, not ours.
set(btr_saved_build_testing ${BUILD_TESTING})
set(BUILD_TESTING OFF)
FetchContent_MakeAvailable(qtkeychain)
set(BUILD_TESTING ${btr_saved_build_testing})
