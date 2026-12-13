# SPDX-License-Identifier: MIT
# GDCM with its bundled codecs: IJG JPEG (8, 12 and 16 bit, baseline and lossless), CharLS (JPEG-LS),
# OpenJPEG (JPEG 2000), RLE, zlib and expat. Nothing from the system, so every platform decodes the
# same transfer syntaxes. ARCHITECTURE.md explains the choice over DCMTK.
include(FetchContent)
set(GDCM_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(GDCM_BUILD_APPLICATIONS OFF CACHE BOOL "" FORCE)
set(GDCM_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(GDCM_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GDCM_BUILD_DOCBOOK_MANPAGES OFF CACHE BOOL "" FORCE)
set(GDCM_DOCUMENTATION OFF CACHE BOOL "" FORCE)
set(GDCM_WRAP_PYTHON OFF CACHE BOOL "" FORCE)
set(GDCM_WRAP_CSHARP OFF CACHE BOOL "" FORCE)
set(GDCM_WRAP_JAVA OFF CACHE BOOL "" FORCE)
set(GDCM_USE_VTK OFF CACHE BOOL "" FORCE)
foreach(lib EXPAT OPENJPEG ZLIB CHARLS UUID LJPEG OPENSSL POPPLER JSON PAPYRUS3 SOCKETXX LIBXML2)
  set(GDCM_USE_SYSTEM_${lib} OFF CACHE BOOL "" FORCE)
endforeach()
set(BUILD_TESTING_SAVED ${BUILD_TESTING})
FetchContent_Declare(gdcm GIT_REPOSITORY https://github.com/malaterre/GDCM.git GIT_TAG v3.2.11 GIT_SHALLOW TRUE
                     SYSTEM EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(gdcm)
set(BUILD_TESTING ${BUILD_TESTING_SAVED})

add_library(btr_gdcm INTERFACE)
target_link_libraries(btr_gdcm INTERFACE gdcmMSFF gdcmDSED gdcmCommon gdcmDICT gdcmIOD)
target_include_directories(btr_gdcm SYSTEM INTERFACE
  ${gdcm_SOURCE_DIR}/Source/Common ${gdcm_BINARY_DIR}/Source/Common
  ${gdcm_SOURCE_DIR}/Source/DataStructureAndEncodingDefinition
  ${gdcm_SOURCE_DIR}/Source/MediaStorageAndFileFormat
  ${gdcm_SOURCE_DIR}/Source/DataDictionary
  ${gdcm_SOURCE_DIR}/Source/InformationObjectDefinition)
