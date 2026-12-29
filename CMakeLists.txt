# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
cmake_minimum_required(VERSION 3.16)
project(thoughtcrime VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(ANDROID)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()
# Keep extensions enabled for upstream third_party (libvorbis uses alloca);
# Thoughtcrime's own targets strictly enforce -std=c11 -pedantic via tc_options.
set(CMAKE_C_EXTENSIONS ON)

# Allow older pinned third-party CMakeLists (e.g. libvorbis 1.3.7) on CMake 4.x.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "" FORCE)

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

# --- Pinned third-party libraries (static, warnings disabled) ---
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(INSTALL_DOCS OFF CACHE BOOL "" FORCE)
set(INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
set(INSTALL_CMAKE_PACKAGE_MODULE OFF CACHE BOOL "" FORCE)
set(OPUS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)

add_subdirectory(third_party/libogg EXCLUDE_FROM_ALL)
set(OGG_INCLUDE_DIR "${CMAKE_SOURCE_DIR}/third_party/libogg/include" "${CMAKE_BINARY_DIR}/third_party/libogg/include" CACHE PATH "" FORCE)
set(OGG_LIBRARY ogg CACHE STRING "" FORCE)
add_subdirectory(third_party/libvorbis EXCLUDE_FROM_ALL)
if(MINGW)
    # Opus otherwise links GCC's GPL-licensed libssp on MinGW.
    set(OPUS_STACK_PROTECTOR OFF CACHE BOOL "" FORCE)
    set(OPUS_FORTIFY_SOURCE OFF CACHE BOOL "" FORCE)
endif()
add_subdirectory(third_party/opus EXCLUDE_FROM_ALL)

# opusfile (4 core C files, no HTTP/OpenSSL dependency)
add_library(tc_opusfile STATIC
    third_party/opusfile/src/info.c
    third_party/opusfile/src/internal.c
    third_party/opusfile/src/opusfile.c
    third_party/opusfile/src/stream.c
)
target_include_directories(tc_opusfile SYSTEM PUBLIC
    ${CMAKE_SOURCE_DIR}/third_party/opusfile/include
    ${CMAKE_SOURCE_DIR}/third_party/libogg/include
    ${CMAKE_BINARY_DIR}/third_party/libogg/include
    ${CMAKE_SOURCE_DIR}/third_party/opus/include
)
target_compile_options(tc_opusfile PRIVATE -w)
target_link_libraries(tc_opusfile PUBLIC opus ogg m)

# libebur128 (loudness measurement)
add_library(tc_ebur128 STATIC
    third_party/libebur128/ebur128/ebur128.c
)
target_include_directories(tc_ebur128 SYSTEM PUBLIC
    ${CMAKE_SOURCE_DIR}/third_party/libebur128/ebur128
    ${CMAKE_SOURCE_DIR}/third_party/libebur128/ebur128/queue
)
target_compile_options(tc_ebur128 PRIVATE -w)
target_compile_definitions(tc_ebur128 PRIVATE _GNU_SOURCE)
target_link_libraries(tc_ebur128 PUBLIC m)

# dr_libs single-TU implementation
add_library(tc_dr_libs STATIC
    src/scan/tc_third_party_impl.c
)
target_include_directories(tc_dr_libs SYSTEM PUBLIC
    ${CMAKE_SOURCE_DIR}/third_party/dr_libs
)
target_compile_options(tc_dr_libs PRIVATE -w)

# miniaudio output backend (separate TU, warnings silenced)
add_library(tc_miniaudio STATIC
    src/daemon/tc_audio_output_ma.c
)
target_include_directories(tc_miniaudio SYSTEM PUBLIC
    ${CMAKE_SOURCE_DIR}/third_party/miniaudio
)
target_include_directories(tc_miniaudio PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_options(tc_miniaudio PRIVATE -w)
if(ANDROID)
    target_link_libraries(tc_miniaudio PUBLIC m dl log android)
elseif(WIN32)
    target_link_libraries(tc_miniaudio PUBLIC winmm ole32 uuid)
else()
    target_link_libraries(tc_miniaudio PUBLIC m pthread dl)
endif()

# LVGL 9.6.1 (static C library, no C++/ThorVG/demos/examples)
option(TC_BUILD_UI "Build tpd with LVGL + SDL2" ON)
option(TC_FRAMEBUFFER_OUTPUT "Use Linux framebuffer output for tpd" OFF)
if(TC_BUILD_UI)
    set(LV_BUILD_CONF_PATH "${CMAKE_SOURCE_DIR}/src/ui/lv_conf.h" CACHE PATH "" FORCE)
    set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
    set(CONFIG_LV_USE_THORVG_INTERNAL OFF CACHE BOOL "" FORCE)
    add_subdirectory(third_party/lvgl EXCLUDE_FROM_ALL)
    target_compile_options(lvgl PRIVATE -w)

    if(NOT TC_FRAMEBUFFER_OUTPUT)
    # SDL2 2.32.4 (static, no tests)
    if(ANDROID)
        set(SDL_SHARED ON CACHE BOOL "" FORCE)
    else()
        set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    endif()
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_WERROR OFF CACHE BOOL "" FORCE)
    add_subdirectory(third_party/sdl2 EXCLUDE_FROM_ALL)
    endif()
endif()

# --- Thoughtcrime core libraries ---
if(WIN32)
    add_library(tc_platform STATIC src/platform/tc_platform_windows.c)
    target_link_libraries(tc_platform PUBLIC advapi32 shell32 user32)
elseif(ANDROID)
    add_library(tc_platform STATIC src/platform/tc_platform_posix.c
        src/platform/tc_tray_none.c)
else()
    add_library(tc_platform STATIC src/platform/tc_platform_posix.c
        src/platform/tc_tray_linux.c)
    target_link_libraries(tc_platform PUBLIC ${CMAKE_DL_LIBS})
endif()
target_link_libraries(tc_platform PUBLIC tc_options)

add_library(tc_common STATIC
    src/common/tc_library.c
    src/common/tc_text.c
    src/common/tc_config.c
    src/common/tc_smart.c
)
target_link_libraries(tc_common PUBLIC tc_platform m)

add_library(tc_scan STATIC
    src/scan/tc_id3.c
    src/scan/tc_codec_file.c
    src/scan/tc_mood.c
    src/scan/tc_audio_scan.c
    src/scan/tc_scanner.c
)
target_link_libraries(tc_scan PUBLIC
    tc_common
    tc_dr_libs
    tc_ebur128
    tc_opusfile
    vorbisfile
    vorbis
    ogg
    m
)

add_library(tc_audio STATIC
    src/daemon/tc_ring.c
    src/daemon/tc_decoder.c
    src/daemon/tc_audio_engine.c
    src/daemon/tc_state.c
    src/daemon/tc_protocol.c
    src/daemon/tc_playback.c
)
target_link_libraries(tc_audio PUBLIC tc_scan tc_miniaudio)

# --- Executables ---
add_executable(mom src/scan/main.c)
target_link_libraries(mom PRIVATE tc_scan)

add_executable(moth src/daemon/main.c)
target_link_libraries(moth PRIVATE tc_audio)

add_library(tc_ui_model STATIC
    src/ui/tc_theme.c
    src/ui/tc_model.c
    src/ui/tc_client.c
    src/ui/tc_views.c
)
target_link_libraries(tc_ui_model PUBLIC tc_common)

# Vendored font data is third-party code: no warnings.
set_source_files_properties(third_party/fonts/tc_font_ext.c PROPERTIES
    COMPILE_OPTIONS "-w" COMPILE_DEFINITIONS LV_LVGL_H_INCLUDE_SIMPLE)
if(NOT ANDROID)
add_executable(tpd src/ui/main.c src/ui/tc_ui.c src/ui/tc_app.c)
if(TC_BUILD_UI)
    target_sources(tpd PRIVATE third_party/fonts/tc_font_ext.c)
    if(TC_FRAMEBUFFER_OUTPUT)
        target_sources(tpd PRIVATE src/platform/tc_framebuffer.c)
        target_compile_definitions(tpd PRIVATE TC_FRAMEBUFFER_OUTPUT=1)
        target_link_libraries(tpd PRIVATE tc_ui_model lvgl)
    else()
    target_link_libraries(tpd PRIVATE tc_ui_model lvgl SDL2-static)
    target_include_directories(tpd SYSTEM PRIVATE
        ${CMAKE_SOURCE_DIR}/third_party/lvgl
        ${CMAKE_SOURCE_DIR}/third_party/sdl2/include
    )
    target_compile_definitions(tpd PRIVATE LV_CONF_INCLUDE_SIMPLE=1)
    target_include_directories(tpd PRIVATE ${CMAKE_SOURCE_DIR}/src/ui)
    endif()
else()
    target_link_libraries(tpd PRIVATE tc_ui_model)
endif()
elseif(TC_BUILD_UI)
    add_library(thoughtcrime_core SHARED src/platform/tc_android_jni.c)
    target_link_libraries(thoughtcrime_core PRIVATE tc_audio)
    set_source_files_properties(src/ui/main.c PROPERTIES COMPILE_DEFINITIONS "main=SDL_main")
    add_library(thoughtcrime_ui SHARED src/ui/main.c src/ui/tc_ui.c src/ui/tc_app.c
        third_party/fonts/tc_font_ext.c)
    target_link_libraries(thoughtcrime_ui PRIVATE thoughtcrime_core tc_ui_model lvgl SDL2)
    target_include_directories(thoughtcrime_ui SYSTEM PRIVATE
        ${CMAKE_SOURCE_DIR}/third_party/lvgl ${CMAKE_SOURCE_DIR}/third_party/sdl2/include)
    target_include_directories(thoughtcrime_ui PRIVATE ${CMAKE_SOURCE_DIR}/src/ui)
    target_compile_definitions(thoughtcrime_ui PRIVATE LV_CONF_INCLUDE_SIMPLE=1 TC_ANDROID_BRIDGE=1)
endif()

add_library(tc_settings_lib STATIC
    src/settings/tc_ini_edit.c
)
target_link_libraries(tc_settings_lib PUBLIC tc_platform)

add_executable(prefd src/settings/main.c)
target_link_libraries(prefd PRIVATE tc_settings_lib)

add_executable(thoughtcrime-sim tools/thoughtcrime-sim.c)
target_link_libraries(thoughtcrime-sim PRIVATE tc_common)

add_executable(thoughtcrime-bench tools/thoughtcrime-bench.c)
target_link_libraries(thoughtcrime-bench PRIVATE tc_ui_model)

# MinGW's wide entry point converts command-line paths to UTF-8.
if(WIN32 AND MINGW)
    foreach(source src/scan/main.c src/daemon/main.c src/ui/main.c src/settings/main.c)
        set_source_files_properties(${source} PROPERTIES COMPILE_DEFINITIONS "main=tc_program_main")
    endforeach()
    foreach(program mom moth tpd prefd)
        target_sources(${program} PRIVATE src/platform/tc_windows_main.c)
        target_link_options(${program} PRIVATE -municode)
    endforeach()
endif()

include(GNUInstallDirs)
if(NOT ANDROID)
    install(TARGETS mom moth tpd prefd
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    )
endif()

# --- Unit tests ---
option(TC_BUILD_TESTS "Build unit tests" ON)
if(TC_BUILD_TESTS)
enable_testing()
add_executable(tc_tests
    tests/test_runner.c
    tests/test_platform.c
    tests/test_library.c
    tests/test_audio_engine.c
    tests/test_protocol.c
    tests/test_smart.c
    tests/test_ui_model.c
    tests/test_views.c
    tests/test_settings.c
    tests/test_app.c
    src/ui/tc_app.c
)
target_link_libraries(tc_tests PRIVATE tc_audio tc_ui_model tc_settings_lib)
add_test(NAME unit_tests COMMAND tc_tests)
endif()

option(TC_FUZZ "Build the Clang libFuzzer parser target" OFF)
if(TC_FUZZ)
    add_executable(tc_fuzz tests/fuzz_parsers.c
        src/daemon/tc_state.c src/daemon/tc_protocol.c)
    target_link_libraries(tc_fuzz PRIVATE tc_scan)
    target_compile_options(tc_fuzz PRIVATE -fsanitize=fuzzer-no-link,address,undefined)
    target_link_options(tc_fuzz PRIVATE -fsanitize=fuzzer,address,undefined)
endif()
