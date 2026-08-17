cmake_minimum_required(VERSION 3.20)

project(FV1SDK VERSION 1.0.0 LANGUAGES C CXX)

set(FV1SDK_RELEASE_CHANNEL "rc1" CACHE STRING
    "Release suffix, for example rc1; empty for a final release")

if(FV1SDK_RELEASE_CHANNEL STREQUAL "")
    set(FV1SDK_RELEASE_STRING "${PROJECT_VERSION}")
else()
    set(FV1SDK_RELEASE_STRING
        "${PROJECT_VERSION}-${FV1SDK_RELEASE_CHANNEL}")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

option(FV1SDK_BUILD_TESTS "Build FV1SDK tests" ON)
option(FV1SDK_ENABLE_WARNINGS "Enable strict compiler warnings" ON)
option(FV1SDK_BUILD_SHARED "Build FV1SDK as a shared library" ON)
option(FV1SDK_BUILD_FUZZERS "Build Clang/libFuzzer targets" OFF)

if(FV1SDK_BUILD_TESTS)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    enable_testing()
endif()

function(fv1sdk_strict_warnings target)
    if(NOT FV1SDK_ENABLE_WARNINGS)
        return()
    endif()

    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    else()
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    endif()
endfunction()

# ---------------------------------------------------------------------------
# PRIVATE/DEVELOPMENT IMPLEMENTATION TARGETS
#
# These aliases deliberately exist only when FV1SDK is consumed from source.
# They are NOT installed/exported and are NOT stable ABI/API promises.
#
# They provide a safe transition path for Spin-FV-1-Emulator's conformance,
# debugger and legacy development tools while product/front-end code migrates
# fully onto FV1SDK::sdk.
# ---------------------------------------------------------------------------

add_library(fv1sdk-core-internal STATIC
    src/core/engine.cpp)
target_include_directories(fv1sdk-core-internal PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
set_target_properties(fv1sdk-core-internal PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    C_VISIBILITY_PRESET hidden
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN YES)
fv1sdk_strict_warnings(fv1sdk-core-internal)

add_library(FV1SDK::core_internal ALIAS fv1sdk-core-internal)

# Temporary source-tree compatibility alias for the current Spin application.
# This alias is never exported or installed.
add_library(FV1::core ALIAS fv1sdk-core-internal)

add_library(fv1sdk-spinasm-internal STATIC
    src/spinasm/spinasm.cpp)
target_include_directories(fv1sdk-spinasm-internal PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
set_target_properties(fv1sdk-spinasm-internal PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN YES)
fv1sdk_strict_warnings(fv1sdk-spinasm-internal)

add_library(FV1SDK::spinasm_internal ALIAS fv1sdk-spinasm-internal)
add_library(FV1::spinasm ALIAS fv1sdk-spinasm-internal)

# ---------------------------------------------------------------------------
# STABLE PUBLIC SDK
# ---------------------------------------------------------------------------

set(FV1SDK_SOURCES
    src/sdk/sdk.cpp
    src/core/engine.cpp
    src/spinasm/spinasm.cpp)

if(FV1SDK_BUILD_SHARED)
    add_library(fv1-sdk SHARED ${FV1SDK_SOURCES})
else()
    add_library(fv1-sdk STATIC ${FV1SDK_SOURCES})
endif()

# Canonical standalone-repository target.
add_library(FV1SDK::sdk ALIAS fv1-sdk)

# Temporary source-tree compatibility alias for existing clients.
# Installed packages expose only FV1SDK::sdk.
add_library(FV1::sdk ALIAS fv1-sdk)

target_include_directories(fv1-sdk PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

target_compile_definitions(fv1-sdk PRIVATE
    FV1_SDK_BUILDING=1
    FV1_SDK_VERSION_STRING="${FV1SDK_RELEASE_STRING}"
    FV1_SDK_VERSION_MAJOR_VALUE=${PROJECT_VERSION_MAJOR}
    FV1_SDK_VERSION_MINOR_VALUE=${PROJECT_VERSION_MINOR}
    FV1_SDK_VERSION_PATCH_VALUE=${PROJECT_VERSION_PATCH})

if(FV1SDK_BUILD_SHARED)
    target_compile_definitions(fv1-sdk PUBLIC FV1_SDK_SHARED=1)

    if(UNIX AND NOT APPLE)
        target_link_options(fv1-sdk PRIVATE
            "LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/cmake/fv1-sdk.map")
    elseif(APPLE)
        target_link_options(fv1-sdk PRIVATE
            "-Wl,-exported_symbols_list,${CMAKE_CURRENT_SOURCE_DIR}/cmake/fv1-sdk.exports")
    endif()
endif()

set_target_properties(fv1-sdk PROPERTIES
    EXPORT_NAME sdk
    VERSION ${PROJECT_VERSION}
    SOVERSION 1
    C_VISIBILITY_PRESET hidden
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN YES)

fv1sdk_strict_warnings(fv1-sdk)

# ---------------------------------------------------------------------------
# INSTALLABLE PACKAGE
#
# Keep this deliberately narrow. Private engine/compiler headers and source-
# tree development targets do not become part of the installed package.
# ---------------------------------------------------------------------------

install(TARGETS fv1-sdk
    EXPORT FV1SDKTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/include/fv1/sdk.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/fv1/sdk_debug.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/fv1/sdk.hpp
    ${CMAKE_CURRENT_SOURCE_DIR}/include/fv1/module.modulemap
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/fv1)

configure_package_config_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/FV1SDKConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/FV1SDKConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/FV1SDK)

write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/FV1SDKConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion)

install(EXPORT FV1SDKTargets
    FILE FV1SDKTargets.cmake
    NAMESPACE FV1SDK::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/FV1SDK)

install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/FV1SDKConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/FV1SDKConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/FV1SDK)

# ---------------------------------------------------------------------------
# TESTS
# ---------------------------------------------------------------------------

if(FV1SDK_BUILD_TESTS)
    add_executable(fv1sdk-core-tests tests/test_core.cpp)
    target_link_libraries(fv1sdk-core-tests PRIVATE FV1SDK::core_internal)
    fv1sdk_strict_warnings(fv1sdk-core-tests)
    add_test(NAME fv1sdk-core-tests COMMAND fv1sdk-core-tests)

    add_executable(fv1sdk-numeric-boundary-tests
        tests/test_numeric_boundaries.cpp)
    target_link_libraries(fv1sdk-numeric-boundary-tests
        PRIVATE FV1SDK::core_internal)
    fv1sdk_strict_warnings(fv1sdk-numeric-boundary-tests)
    add_test(NAME fv1sdk-numeric-boundary-tests
        COMMAND fv1sdk-numeric-boundary-tests)

    add_executable(fv1sdk-instruction-contract-tests
        tests/test_instruction_contract.cpp)
    target_link_libraries(fv1sdk-instruction-contract-tests
        PRIVATE FV1SDK::core_internal)
    fv1sdk_strict_warnings(fv1sdk-instruction-contract-tests)
    add_test(NAME fv1sdk-instruction-contract-tests
        COMMAND fv1sdk-instruction-contract-tests)

    add_executable(fv1sdk-spinasm-tests tests/test_spinasm.cpp)
    target_link_libraries(fv1sdk-spinasm-tests
        PRIVATE FV1SDK::spinasm_internal)
    fv1sdk_strict_warnings(fv1sdk-spinasm-tests)
    add_test(NAME fv1sdk-spinasm-tests COMMAND fv1sdk-spinasm-tests)

    add_executable(fv1-sdk-c-api-tests tests/sdk/test_sdk_c.c)
    target_link_libraries(fv1-sdk-c-api-tests PRIVATE FV1SDK::sdk)
    fv1sdk_strict_warnings(fv1-sdk-c-api-tests)
    add_test(NAME fv1-sdk-c-api-tests COMMAND fv1-sdk-c-api-tests)

    add_executable(fv1-sdk-debug-api-tests tests/sdk/test_sdk_debug.c)
    target_link_libraries(fv1-sdk-debug-api-tests PRIVATE FV1SDK::sdk)
    fv1sdk_strict_warnings(fv1-sdk-debug-api-tests)
    add_test(NAME fv1-sdk-debug-api-tests COMMAND fv1-sdk-debug-api-tests)

    add_executable(fv1-sdk-cpp-wrapper-tests tests/sdk/test_sdk_cpp.cpp)
    target_link_libraries(fv1-sdk-cpp-wrapper-tests PRIVATE FV1SDK::sdk)
    fv1sdk_strict_warnings(fv1-sdk-cpp-wrapper-tests)
    add_test(NAME fv1-sdk-cpp-wrapper-tests COMMAND fv1-sdk-cpp-wrapper-tests)

    add_executable(fv1-sdk-abi-layout-tests tests/sdk/test_sdk_abi_layout.c)
    target_link_libraries(fv1-sdk-abi-layout-tests PRIVATE FV1SDK::sdk)
    fv1sdk_strict_warnings(fv1-sdk-abi-layout-tests)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(fv1-sdk-abi-layout-tests PRIVATE -fshort-enums)
    endif()
    add_test(NAME fv1-sdk-abi-layout-tests COMMAND fv1-sdk-abi-layout-tests)

    add_executable(fv1-sdk-abi-backcompat-0_9-tests
        tests/sdk/test_sdk_c.c)
    target_include_directories(fv1-sdk-abi-backcompat-0_9-tests BEFORE PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/sdk/abi-baseline/0.9.0)
    target_link_libraries(fv1-sdk-abi-backcompat-0_9-tests PRIVATE FV1SDK::sdk)
    fv1sdk_strict_warnings(fv1-sdk-abi-backcompat-0_9-tests)
    add_test(NAME fv1-sdk-abi-backcompat-0_9-tests
        COMMAND fv1-sdk-abi-backcompat-0_9-tests)

    add_executable(fv1-sdk-abuse-tests tests/sdk/test_sdk_abuse.c)
    target_link_libraries(fv1-sdk-abuse-tests PRIVATE FV1SDK::sdk)
    fv1sdk_strict_warnings(fv1-sdk-abuse-tests)
    add_test(NAME fv1-sdk-abuse-tests COMMAND fv1-sdk-abuse-tests)

    if(FV1SDK_BUILD_SHARED AND UNIX AND NOT APPLE AND CMAKE_NM)
        add_test(NAME sdk-export-surface
            COMMAND ${CMAKE_COMMAND}
                -DSDK_LIBRARY=$<TARGET_FILE:fv1-sdk>
                -DNM_TOOL=${CMAKE_NM}
                -DEXPECTED_SYMBOLS_FILE=${CMAKE_CURRENT_SOURCE_DIR}/cmake/fv1-sdk-symbols.txt
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/sdk/check_exports.cmake)
    endif()

    add_test(NAME installed-sdk-consumer
        COMMAND ${CMAKE_COMMAND}
            -DPROJECT_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}
            -DPROJECT_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
            -DSDK_HOST_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-host
            -DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/installed-sdk-consumer
            -DSDK_BUILD_SHARED=${FV1SDK_BUILD_SHARED}
            "-DSDK_C_FLAGS=${CMAKE_C_FLAGS}"
            "-DSDK_CXX_FLAGS=${CMAKE_CXX_FLAGS}"
            -DCMAKE_GENERATOR_NAME=${CMAKE_GENERATOR}
            -DSDK_BUILD_CONFIG=$<CONFIG>
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/sdk/test_installed_sdk.cmake)

    set_tests_properties(installed-sdk-consumer PROPERTIES TIMEOUT 90)

    set(_fv1sdk_sanitized FALSE)
    if(CMAKE_C_FLAGS MATCHES "-fsanitize"
       OR CMAKE_CXX_FLAGS MATCHES "-fsanitize")
        set(_fv1sdk_sanitized TRUE)
    endif()

    if(FV1SDK_BUILD_SHARED AND NOT _fv1sdk_sanitized)
        add_test(NAME sdk-cross-language-consumers
            COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/sdk/test_cross_language_sdk.py
                --project-binary ${CMAKE_CURRENT_BINARY_DIR}
                --source ${CMAKE_CURRENT_SOURCE_DIR}
                --test-root ${CMAKE_CURRENT_BINARY_DIR}/sdk-cross-language
                --config $<CONFIG>)
        set_tests_properties(sdk-cross-language-consumers PROPERTIES TIMEOUT 180)
    endif()

    # Public-ABI compiler regression helper. This deliberately compiles through
    # FV1SDK::sdk rather than the private C++ SpinASM target so the test proves
    # the exact compiler path external hosts use.
    add_executable(fv1sdk-assemble-file tests/sdk/fv1sdk_assemble_file.c)
    target_link_libraries(fv1sdk-assemble-file PRIVATE FV1SDK::sdk)
    fv1sdk_strict_warnings(fv1sdk-assemble-file)

    add_test(NAME native-spinasm-python-equivalence
        COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/sdk/test_spinasm_python_equivalence.py
            $<TARGET_FILE:fv1sdk-assemble-file>
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/fv1_assembler.py
            ${CMAKE_CURRENT_SOURCE_DIR}/examples/steal-this-dsp-programs
            ${CMAKE_CURRENT_BINARY_DIR}/native-spinasm-equivalence
            fv1sdk)
    set_tests_properties(native-spinasm-python-equivalence PROPERTIES TIMEOUT 90)
endif()

if(FV1SDK_BUILD_FUZZERS)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "FV1SDK fuzzers require Clang/libFuzzer")
    endif()

    add_executable(fuzz-sdk tests/fuzz/fuzz_sdk.cpp)
    target_link_libraries(fuzz-sdk PRIVATE FV1SDK::sdk)
    target_compile_options(fuzz-sdk PRIVATE -fsanitize=fuzzer,address,undefined)
    target_link_options(fuzz-sdk PRIVATE -fsanitize=fuzzer,address,undefined)

    add_executable(fuzz-spinasm tests/fuzz/fuzz_spinasm.cpp)
    target_link_libraries(fuzz-spinasm PRIVATE FV1SDK::spinasm_internal)
    target_compile_options(fuzz-spinasm PRIVATE -fsanitize=fuzzer,address,undefined)
    target_link_options(fuzz-spinasm PRIVATE -fsanitize=fuzzer,address,undefined)
endif()
