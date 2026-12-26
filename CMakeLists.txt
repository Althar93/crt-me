cmake_minimum_required(VERSION 3.28)
project(crt-me VERSION 0.7.0 LANGUAGES CXX)

if(NOT WIN32)
  message(FATAL_ERROR "Only the Windows backend exists so far.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Build the C++ runtime into the program, so another PC needs nothing installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
# Keep the folder it was built in out of the program's file names.
file(TO_NATIVE_PATH "${CMAKE_SOURCE_DIR}/" SOURCE_ROOT)

find_program(SLANGC slangc HINTS "$ENV{VULKAN_SDK}/Bin" REQUIRED)

add_executable(crt-me WIN32
  platform/windows/main.cpp
  platform/windows/picture.cpp
  platform/windows/controls.cpp
  platform/windows/window.cpp
  platform/windows/units.cpp
  platform/windows/truesize.cpp
  platform/windows/state.cpp
  platform/windows/tray.cpp
  platform/windows/sliders.cpp
  platform/windows/tests.cpp
  platform/windows/cli.cpp
  platform/windows/about.cpp
  platform/windows/capture.cpp
  platform/windows/image_io.cpp
  platform/windows/profile.cpp
  platform/windows/shadow.cpp
  platform/windows/source_frame.cpp
  platform/windows/user_settings.cpp
  platform/windows/window_snap.cpp
  platform/windows/crt-me.rc
  gpu/d3d11/renderer.cpp)

# Headers are compiled through the files that include them; they are listed for the IDE.
file(GLOB HEADERS CONFIGURE_DEPENDS
  "${CMAKE_SOURCE_DIR}/core/*.h" "${CMAKE_SOURCE_DIR}/gpu/d3d11/*.h" "${CMAKE_SOURCE_DIR}/platform/windows/*.h")
target_sources(crt-me PRIVATE ${HEADERS})
# Show the files in the IDE in the folders they have on disk.
get_target_property(SOURCES crt-me SOURCES)
source_group(TREE "${CMAKE_SOURCE_DIR}" FILES ${SOURCES})

target_include_directories(crt-me PRIVATE .)
target_compile_definitions(crt-me PRIVATE CRTME_VERSION=L"${PROJECT_VERSION}" UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(crt-me PRIVATE /W4 /permissive- /utf-8 "/d1trimfile:${SOURCE_ROOT}")
target_link_libraries(crt-me PRIVATE d3d11 dxgi dcomp windowsapp windowscodecs ole32 oleaut32 dwmapi user32 shell32 comdlg32 comctl32 magnification)

set(SHADER_SRC "${CMAKE_SOURCE_DIR}/shaders/crt.slang")
# Every part is included by crt.slang, so a change to any of them rebuilds all entry points.
file(GLOB SHADER_PARTS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/shaders/*.slang")
set(SHADER_OUT "")
foreach(pair "vsMain:vs_5_0" "signalMain:ps_5_0" "linesMain:ps_5_0" "tubeMain:ps_5_0"
    "haloEmissionMain:ps_5_0" "haloMain:ps_5_0"
    "encodeMain:ps_5_0" "decodeMain:ps_5_0"
    "supplyMain:ps_5_0" "trailMain:ps_5_0" "domeMain:ps_5_0" "burnMain:ps_5_0"
    "faceMain:ps_5_0" "bloomAcrossMain:ps_5_0" "bloomDownMain:ps_5_0")
  string(REPLACE ":" ";" parts ${pair})
  list(GET parts 0 entry)
  list(GET parts 1 profile)
  set(out "${CMAKE_BINARY_DIR}/shaders/${entry}.cso")
  add_custom_command(
    OUTPUT ${out}
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/shaders"
    COMMAND ${SLANGC} ${SHADER_SRC} -target dxbc -profile ${profile} -entry ${entry} -o ${out}
    DEPENDS ${SHADER_PARTS}
    VERBATIM)
  list(APPEND SHADER_OUT ${out})
endforeach()
# SOURCES only lists the files in the IDE's project.
add_custom_target(shaders DEPENDS ${SHADER_OUT} SOURCES ${SHADER_PARTS})
source_group(TREE "${CMAKE_SOURCE_DIR}" FILES ${SHADER_PARTS})
add_dependencies(crt-me shaders)

add_custom_command(TARGET crt-me POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_BINARY_DIR}/shaders" "$<TARGET_FILE_DIR:crt-me>/shaders"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/room" "$<TARGET_FILE_DIR:crt-me>/room"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/units" "$<TARGET_FILE_DIR:crt-me>/units"
  VERBATIM)
