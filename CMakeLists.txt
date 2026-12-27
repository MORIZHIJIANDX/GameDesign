cmake_minimum_required(VERSION 3.20)
project(PixelArad LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT WIN32)
    message(FATAL_ERROR "PixelArad Engine currently targets Windows PC (D3D12).")
endif()

# Locate DXC runtime DLLs from Windows SDK for Shader Model 6.0+ compilation & hot-reload
find_file(DXCOMPILER_DLL
    NAMES dxcompiler.dll
    HINTS
        "C:/Program Files (x86)/Windows Kits/10/bin/10.0.22621.0/x64"
        "C:/Program Files (x86)/Windows Kits/10/bin/10.0.22000.0/x64"
        "C:/Program Files (x86)/Windows Kits/10/bin/10.0.20348.0/x64"
        "D:/VulkanSdk/Bin"
)
find_file(DXIL_DLL
    NAMES dxil.dll
    HINTS
        "C:/Program Files (x86)/Windows Kits/10/bin/10.0.22621.0/x64"
        "C:/Program Files (x86)/Windows Kits/10/bin/10.0.22000.0/x64"
        "C:/Program Files (x86)/Windows Kits/10/bin/10.0.20348.0/x64"
        "D:/VulkanSdk/Bin"
)

# ------------------------------------------------------------------------------
# Third-Party Static Library (Dear ImGui + D3D12MA)
# ------------------------------------------------------------------------------
add_library(PixelAradThirdParty STATIC
    third_party/d3d12ma/D3D12MemAlloc.cpp
    third_party/imgui/imgui.cpp
    third_party/imgui/imgui_draw.cpp
    third_party/imgui/imgui_tables.cpp
    third_party/imgui/imgui_widgets.cpp
    third_party/imgui/backends/imgui_impl_win32.cpp
    third_party/imgui/backends/imgui_impl_dx12.cpp
)
target_include_directories(PixelAradThirdParty PUBLIC
    ${CMAKE_SOURCE_DIR}/third_party
    ${CMAKE_SOURCE_DIR}/third_party/imgui
    ${CMAKE_SOURCE_DIR}/third_party/imgui/backends
    ${CMAKE_SOURCE_DIR}/third_party/d3d12ma
    ${CMAKE_SOURCE_DIR}/third_party/nlohmann
    ${CMAKE_SOURCE_DIR}/third_party/stb
    ${CMAKE_SOURCE_DIR}/third_party/cgltf
    ${CMAKE_SOURCE_DIR}/third_party/miniaudio
)
target_compile_definitions(PixelAradThirdParty PUBLIC
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    UNICODE
    _UNICODE
)
if(MSVC)
    target_compile_options(PixelAradThirdParty PRIVATE /W0 /utf-8 /EHsc)
endif()

# ------------------------------------------------------------------------------
# PixelArad Core Engine Static Library
# ------------------------------------------------------------------------------
file(GLOB_RECURSE ENGINE_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_SOURCE_DIR}/engine/src/*.cpp
)
add_library(PixelAradEngine STATIC ${ENGINE_SOURCES})
target_include_directories(PixelAradEngine PUBLIC
    ${CMAKE_SOURCE_DIR}/engine/include
)
target_link_libraries(PixelAradEngine PUBLIC
    PixelAradThirdParty
    d3d12.lib
    dxgi.lib
    dxcompiler.lib
    dxguid.lib
    ws2_32.lib
    winmm.lib
    xinput.lib
)
target_compile_definitions(PixelAradEngine PUBLIC
    PA_SOURCE_ROOT="${CMAKE_SOURCE_DIR}"
)
if(MSVC)
    target_compile_options(PixelAradEngine PRIVATE
        /W4 /wd4100 /wd4201 /wd4324 /wd4189 /wd4996
        /permissive- /utf-8 /EHsc /MP
    )
endif()

# ------------------------------------------------------------------------------
# PixelArad Demo Game Executable
# ------------------------------------------------------------------------------
file(GLOB_RECURSE DEMO_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_SOURCE_DIR}/demo/src/*.cpp
)
add_executable(PixelAradDemo ${DEMO_SOURCES})
target_link_libraries(PixelAradDemo PRIVATE PixelAradEngine)
if(MSVC)
    target_compile_options(PixelAradDemo PRIVATE
        /W4 /wd4100 /wd4201 /wd4324 /wd4189 /wd4996
        /permissive- /utf-8 /EHsc /MP
    )
endif()

# Copy DXC runtime DLLs next to executable
if(DXCOMPILER_DLL)
    add_custom_command(TARGET PixelAradDemo POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${DXCOMPILER_DLL}" "$<TARGET_FILE_DIR:PixelAradDemo>"
    )
endif()
if(DXIL_DLL)
    add_custom_command(TARGET PixelAradDemo POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${DXIL_DLL}" "$<TARGET_FILE_DIR:PixelAradDemo>"
    )
endif()
