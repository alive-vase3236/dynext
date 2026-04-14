# dyn-fm-index / batch-fm-index executables

find_package(spdlog 1.6 REQUIRED)
find_package(GSL REQUIRED)

find_path(SDSL_INCLUDE_DIR
  NAMES sdsl/suffix_arrays.hpp
  HINTS $ENV{SDSL_ROOT}/include /usr/local/include /usr/include)
find_library(SDSL_LIBRARY NAMES sdsl)
if(NOT SDSL_INCLUDE_DIR OR NOT SDSL_LIBRARY)
  message(FATAL_ERROR "SDSL Lite not found!")
endif()

find_library(DIVSUFSORT_LIBRARY divsufsort REQUIRED)
find_library(DIVSUFSORT64_LIBRARY divsufsort64 REQUIRED)

set(_APP_SOURCES_DIR ${CMAKE_CURRENT_SOURCE_DIR})
set(_APP_VENDOR_DIR ${_APP_SOURCES_DIR}/third_party)

add_executable(batch-fm-index ${_APP_SOURCES_DIR}/batch-fm-index.cpp)
set_target_properties(batch-fm-index PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)
target_compile_definitions(batch-fm-index PRIVATE WITH_INOTIFY)
target_include_directories(batch-fm-index PRIVATE
  ${SDSL_INCLUDE_DIR}
  ${_APP_SOURCES_DIR}
  ${_APP_VENDOR_DIR})
target_link_libraries(batch-fm-index PRIVATE
  ${SDSL_LIBRARY}
  ${DIVSUFSORT_LIBRARY}
  ${DIVSUFSORT64_LIBRARY}
  spdlog::spdlog)

add_executable(dyn-fm-index ${_APP_SOURCES_DIR}/dyn-fm-index.cpp)
set_target_properties(dyn-fm-index PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)
target_compile_definitions(dyn-fm-index PRIVATE WITH_INOTIFY)
target_include_directories(dyn-fm-index PRIVATE
  ${SDSL_INCLUDE_DIR}
  ${_APP_SOURCES_DIR}
  ${_APP_VENDOR_DIR}
  ${CMAKE_SOURCE_DIR}/include
  ${CMAKE_SOURCE_DIR}/external)
target_link_libraries(dyn-fm-index PRIVATE
  ${SDSL_LIBRARY}
  ${DIVSUFSORT_LIBRARY}
  ${DIVSUFSORT64_LIBRARY}
  atomic
  spdlog::spdlog
  GSL::gsl)
