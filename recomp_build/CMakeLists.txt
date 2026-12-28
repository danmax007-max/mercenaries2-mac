# mercenaries2 - ReXGlue Recompiled Project
#
# SDK boilerplate lives in generated/rexglue.cmake.

cmake_minimum_required(VERSION 3.25)
if(APPLE)
    project(mercenaries2 LANGUAGES CXX OBJCXX)
else()
    project(mercenaries2 LANGUAGES CXX)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Default to the workspace-local ReXGlue SDK install prefix if not provided
if(DEFINED ENV{REXSDK} AND NOT "$ENV{REXSDK}" STREQUAL "")
    list(PREPEND CMAKE_PREFIX_PATH "$ENV{REXSDK}")
else()
    list(APPEND CMAKE_PREFIX_PATH "/Volumes/tb2/mercenaries2-mac/thirdparty/rexglue-sdk/out/install/mac-arm64")
endif()

include(generated/rexglue.cmake)

# Compile-speed safeguard (from Fable 2): disable optimization and Apple Clang
# GlobalISel on the massive startup registration/init TUs so Ninja does not stall.
set(_MERCENARIES2_HEAVY_INIT_TUS
    "${CMAKE_CURRENT_SOURCE_DIR}/generated/default/mercenaries2_register.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/generated/default/mercenaries2_init.cpp"
)
foreach(_tu IN LISTS _MERCENARIES2_HEAVY_INIT_TUS)
    if(EXISTS "${_tu}")
        set_property(SOURCE "${_tu}" APPEND PROPERTY COMPILE_OPTIONS -O0 -fno-global-isel)
        set_property(SOURCE "${_tu}" PROPERTY SKIP_PRECOMPILE_HEADERS ON)
    endif()
endforeach()

# Sources (Phase 3 runtime plumbing)
set(MERCENARIES2_SOURCES
    src/main.cpp
    src/crash_diag.cpp
    src/dispatch_tolerance.cpp
    src/stubs.cpp
    src/xam_trace.cpp
)

if(WIN32)
    add_executable(mercenaries2 WIN32 ${MERCENARIES2_SOURCES})
else()
    add_executable(mercenaries2 ${MERCENARIES2_SOURCES})
endif()

if(APPLE)
    target_sources(mercenaries2 PRIVATE src/macos_ui/mercenaries2_menu.mm)
    set_source_files_properties(src/macos_ui/mercenaries2_menu.mm PROPERTIES
        COMPILE_OPTIONS "-fobjc-arc")
    target_link_libraries(mercenaries2 PRIVATE "-framework AppKit" "-framework Cocoa")
    target_link_options(mercenaries2 PRIVATE "-Wl,-headerpad_max_install_names")
endif()

rexglue_setup_target(mercenaries2 GPU_PLUGINS xenos)
