cmake_minimum_required(VERSION 3.20)
project(AutonomousAIO VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Modern Compiler Flags (Zero Warnings for our code, suppress vendor)
if(MSVC)
    add_compile_options(/W3 /permissive- /utf-8 /Zi /FS)
    set(VENDOR_WARN_FLAGS "/W0")
else()
    add_compile_options(-Wall -Wextra -Wpedantic -g -Wno-int-conversion -Wno-error=int-conversion)
    set(VENDOR_WARN_FLAGS "-w")
endif()

# CRT Strategy: MultiThreaded (/MT) for zero-dependency portability
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# libmem Source-Only Core Strategy (Full Source Integration)
set(LIBMEM_DIR "${CMAKE_SOURCE_DIR}/vendor/libmem")

file(GLOB_RECURSE LIBMEM_CORE_SOURCES 
    "${LIBMEM_DIR}/src/win/*.c"
    "${LIBMEM_DIR}/src/common/*.c"
    "${LIBMEM_DIR}/src/common/*.cpp"
    "${LIBMEM_DIR}/internal/winutils/*.c"
)

# Filter: Remove non-x86 architectures to avoid LNK2005 (Duplicate symbols)
list(FILTER LIBMEM_CORE_SOURCES EXCLUDE REGEX "src/common/arch/(aarch64|generic)\\.c")

# Exclude ASM features and demangler
list(REMOVE_ITEM LIBMEM_CORE_SOURCES "${LIBMEM_DIR}/src/common/asm.c")
list(REMOVE_ITEM LIBMEM_CORE_SOURCES "${LIBMEM_DIR}/internal/demangler/demangler.cpp")

# Add the stubs for excluded ASM features
list(APPEND LIBMEM_CORE_SOURCES "${LIBMEM_DIR}/src/common/stubs.c")

# ImGui Core
set(IMGUI_DIR "${CMAKE_SOURCE_DIR}/vendor/imgui")
set(IMGUI_SOURCES
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_dx11.cpp
    ${IMGUI_DIR}/backends/imgui_impl_win32.cpp
)

# Vendor Library (Separate to suppress warnings)
add_library(vendor_libs STATIC 
    ${LIBMEM_CORE_SOURCES}
    ${IMGUI_SOURCES}
)
target_compile_options(vendor_libs PRIVATE ${VENDOR_WARN_FLAGS})
target_compile_features(vendor_libs PRIVATE cxx_std_23 c_std_11)
target_include_directories(vendor_libs PUBLIC
    ${LIBMEM_DIR}/include
    ${LIBMEM_DIR}/internal
    ${LIBMEM_DIR}/src/common
    vendor/imgui
    vendor/imgui/backends
)
target_compile_definitions(vendor_libs PUBLIC 
    LM_EXPORT= 
    _CRT_SECURE_NO_WARNINGS
    alloca=_alloca
)

set(APP_SOURCES
    src/main.cpp
    src/core/MemoryEngine.cpp
    src/core/ProcessDetector.cpp
    src/vision/VisualAgent.cpp
    src/ui/OverlayManager.cpp
    src/logic/LogicHub.cpp
    src/ai/OllamaClient.cpp
)

add_executable(AutonomousAIO ${APP_SOURCES})
target_compile_features(AutonomousAIO PRIVATE cxx_std_23 c_std_11)

# Combined Include Path
target_include_directories(AutonomousAIO PRIVATE
    include
    src
    src/ai
)

# Linkage: Native Windows APIs & Vendor
target_link_libraries(AutonomousAIO PRIVATE
    vendor_libs
    ntdll.lib
    winmm.lib
    shlwapi.lib
    user32.lib
    kernel32.lib
    advapi32.lib
    psapi.lib
    shell32.lib
    ole32.lib
    dbghelp.lib
    d3d11
    d3dcompiler
    dwmapi
    winhttp.lib
)

# Keep both common launch paths in sync to avoid stale binaries
# when switching between Ninja and Visual Studio workflows.
# ADDITION: Automatisches Update für den NEW_TRAINER Pfad laut Benutzerregel.
add_custom_command(TARGET AutonomousAIO POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/Release"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:AutonomousAIO>"
            "${CMAKE_BINARY_DIR}/AutonomousAIO.exe"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:AutonomousAIO>"
            "${CMAKE_BINARY_DIR}/Release/AutonomousAIO.exe"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:AutonomousAIO>"
            "C:/Users/rene_/Documents/NEW_TRAINER/build/AutonomousAIO.exe"
)
