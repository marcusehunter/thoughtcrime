# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
cmake_minimum_required(VERSION 3.16)
project(thoughtcrime VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(TC_SANITIZE "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

# Reproducible build path remapping when supported by compiler.
include(CheckCCompilerFlag)
check_c_compiler_flag("-ffile-prefix-map=${CMAKE_SOURCE_DIR}=." TC_HAS_FILE_PREFIX_MAP)
check_c_compiler_flag("-fdebug-prefix-map=${CMAKE_SOURCE_DIR}=." TC_HAS_DEBUG_PREFIX_MAP)

add_library(tc_options INTERFACE)
target_compile_options(tc_options INTERFACE
    -std=c11
    -pedantic
    -Wall
    -Wextra
    -Werror
)
if(TC_HAS_FILE_PREFIX_MAP)
    target_compile_options(tc_options INTERFACE
        "-ffile-prefix-map=${CMAKE_SOURCE_DIR}=."
        "-ffile-prefix-map=${CMAKE_BINARY_DIR}=build"
    )
elseif(TC_HAS_DEBUG_PREFIX_MAP)
    target_compile_options(tc_options INTERFACE
        "-fdebug-prefix-map=${CMAKE_SOURCE_DIR}=."
        "-fdebug-prefix-map=${CMAKE_BINARY_DIR}=build"
    )
endif()

if(TC_SANITIZE)
    target_compile_options(tc_options INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer -g)
    target_link_options(tc_options INTERFACE -fsanitize=address,undefined)
endif()

target_include_directories(tc_options INTERFACE ${CMAKE_SOURCE_DIR}/src)

# Platform library (POSIX.1-2008 for Unix/Linux targets).
add_library(tc_platform STATIC
    src/platform/tc_platform_posix.c
)
target_link_libraries(tc_platform PUBLIC tc_options)

# Core executables.
add_executable(recdep src/scan/main.c)
target_link_libraries(recdep PRIVATE tc_platform)

add_executable(moart src/daemon/main.c)
target_link_libraries(moart PRIVATE tc_platform)

add_executable(tpd src/ui/main.c)
target_link_libraries(tpd PRIVATE tc_platform)

add_executable(thoughtcrime-settings src/settings/main.c)
target_link_libraries(thoughtcrime-settings PRIVATE tc_platform)

include(GNUInstallDirs)
install(TARGETS recdep moart tpd thoughtcrime-settings
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

# Unit tests.
enable_testing()
add_executable(tc_tests
    tests/test_runner.c
    tests/test_platform.c
)
target_link_libraries(tc_tests PRIVATE tc_platform)
add_test(NAME unit_tests COMMAND tc_tests)
