cmake_minimum_required(VERSION 3.22)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED True)

project("DynExt" VERSION 0.1.0)

set(debug false)
set(tests True)
set(apps True)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin")

add_compile_options(-Iinclude -Iexternal -mcx16 -march=native -Wno-attributes)

find_package(OpenMP REQUIRED)
add_compile_options(${OpenMP_CXX_FLAGS})
link_libraries(OpenMP::OpenMP_CXX)

if (debug)
    add_compile_options(-g -O0 -Wall)
    add_compile_options(-fsanitize=address)
    add_link_options(-fsanitize=address)
    add_compile_options(-fsanitize=undefined)
    add_link_options(-fsanitize=undefined)
else()
    add_compile_options(-O3 -g -Wall)
endif()

if (tests)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin/tests")

    set(framework_tests
        mutable_buffer_tests
        rangequery_tests
        rangecount_tests
        de_level_tag
        de_level_tomb
        de_level_concurrent
        de_tier_tag
        de_tier_tomb
        de_tier_concurrent
        de_bsm_tag
        de_bsm_tomb
    )

    foreach(t ${framework_tests})
        add_executable(${t} ${CMAKE_CURRENT_SOURCE_DIR}/tests/${t}.cpp)
        target_link_libraries(${t} PUBLIC gsl check subunit pthread atomic)
        target_link_options(${t} PUBLIC -mcx16)
        target_include_directories(${t} PRIVATE include external)
    endforeach()
endif()

if (apps)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin/apps")

    find_package(spdlog 1.6 QUIET)
    find_path(_SDSL_CHECK NAMES sdsl/suffix_arrays.hpp HINTS $ENV{SDSL_ROOT}/include /usr/local/include /usr/include)
    find_library(_DIVSUFSORT_CHECK divsufsort)
    find_library(_DIVSUFSORT64_CHECK divsufsort64)

    if (spdlog_FOUND AND _SDSL_CHECK AND _DIVSUFSORT_CHECK AND _DIVSUFSORT64_CHECK)
        add_subdirectory(apps/dyn-fm-index)
    else()
        message(WARNING "Skipping apps/dyn-fm-index: install libspdlog-dev, libsdsl-dev, libdivsufsort-dev to enable it")
    endif()
endif()
