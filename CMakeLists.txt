cmake_minimum_required(VERSION 3.28)
project(crt-me VERSION 0.8.3 LANGUAGES CXX)

if(NOT WIN32)
  message(FATAL_ERROR "Only the Windows backend exists so far.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Build the C++ runtime into the program, so another PC needs nothing installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
# Keep the folder it was built in out of the program's file names.
file(TO_NATIVE_PATH "${CMAKE_SOURCE_DIR}/" SOURCE_ROOT)

find_package(Vulkan REQUIRED)
find_program(SLANGC slangc HINTS "$ENV{VULKAN_SDK}/Bin" REQUIRED)

# The CRT model and the tube on the GPU, to be built into the program or anything else.
add_library(crt-me-lib STATIC
  src/core/unit.cpp
  src/core/unit_file.cpp
  src/renderer/vulkan_device.cpp
  src/renderer/tube_renderer.cpp)
target_include_directories(crt-me-lib PUBLIC src)
target_include_directories(crt-me-lib SYSTEM PRIVATE third_party) # nlohmann/json
target_link_libraries(crt-me-lib PUBLIC Vulkan::Vulkan)

# The program: what any platform would do (src/app, where nothing may need Windows) and what is
# Windows' own.
add_executable(crt-me-app WIN32
  src/app/picture.cpp
  src/app/set.cpp
  src/app/settings.cpp
  src/app/ui_pass.cpp
  src/app/unit_switch.cpp
  src/platform/windows/main.cpp
  src/platform/windows/picture.cpp
  src/platform/windows/controls.cpp
  src/platform/windows/window.cpp
  src/platform/windows/units.cpp
  src/platform/windows/truesize.cpp
  src/platform/windows/state.cpp
  src/platform/windows/tray.cpp
  src/platform/windows/sliders.cpp
  src/platform/windows/tests.cpp
  src/platform/windows/cli.cpp
  src/platform/windows/about.cpp
  src/platform/windows/capture.cpp
  src/platform/windows/image_io.cpp
  src/platform/windows/shadow.cpp
  src/platform/windows/source_frame.cpp
  src/platform/windows/window_snap.cpp
  src/platform/windows/bridge.cpp
  src/platform/windows/presenter.cpp
  src/platform/windows/screen_renderer.cpp
  src/platform/windows/crt-me.rc)
set_target_properties(crt-me-app PROPERTIES OUTPUT_NAME crt-me)
target_include_directories(crt-me-app SYSTEM PRIVATE third_party) # nlohmann/json

# Headers are compiled through the files that include them; they are listed for the IDE, each with the
# target whose code it is.
file(GLOB LIB_HEADERS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/core/*.h" "${CMAKE_SOURCE_DIR}/src/renderer/*.h")
target_sources(crt-me-lib PRIVATE ${LIB_HEADERS})
file(GLOB APP_HEADERS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/app/*.h" "${CMAKE_SOURCE_DIR}/src/platform/windows/*.h")
target_sources(crt-me-app PRIVATE ${APP_HEADERS})
# Show the files in the IDE in the folders they have on disk.
foreach(target crt-me-lib crt-me-app)
  get_target_property(SOURCES ${target} SOURCES)
  source_group(TREE "${CMAKE_SOURCE_DIR}" FILES ${SOURCES})
endforeach()

target_compile_definitions(crt-me-app PRIVATE CRTME_VERSION=L"${PROJECT_VERSION}")
target_compile_definitions(crt-me-app PRIVATE VK_USE_PLATFORM_WIN32_KHR)
foreach(target crt-me-lib crt-me-app)
  target_compile_definitions(${target} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 "/d1trimfile:${SOURCE_ROOT}")
endforeach()
target_link_libraries(crt-me-app PRIVATE crt-me-lib d3d11 dxgi dcomp windowsapp windowscodecs ole32 oleaut32 dwmapi user32 shell32 comdlg32 comctl32 magnification)

set(SHADER_SRC "${CMAKE_SOURCE_DIR}/src/shaders/crt.slang")
# Every part is included by crt.slang, so a change to any of them rebuilds all entry points.
file(GLOB SHADER_PARTS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/shaders/*.slang")
# What the program draws over the tube is a shader of its own.
set(OVERLAY_SRC "${CMAKE_SOURCE_DIR}/src/shaders/ui/overlay.slang")
set(SHADER_OUT "")
# Each entry point becomes a SPIR-V file of its own. The shifts give the constants, textures and
# sampler the binding numbers the renderer uses (PassSet in src/renderer/vulkan_device.cpp).
set(SHADER_BINDINGS -fvk-b-shift 0 0 -fvk-t-shift 1 0 -fvk-s-shift 16 0)
foreach(entry vsMain signalMain linesMain linesMainFast tubeMain tubeMainDisabled haloEmissionMain haloMain haloMainHalf encodeMain decodeMain
    supplyMain trailMain domeMain burnMain fixedMaskMain faceMain faceMainFast tubeMainFast bloomAcrossMain bloomDownMain
    surroundGridMain surroundMain vsOverlay overlayMain)
  set(out "${CMAKE_BINARY_DIR}/shaders/${entry}.spv")
  set(stage fragment)
  if(entry MATCHES "^vs")
    set(stage vertex)
  endif()
  if(entry MATCHES "[Oo]verlay")
    set(source ${OVERLAY_SRC})
    set(depends ${OVERLAY_SRC} "${CMAKE_SOURCE_DIR}/src/shaders/common.slang")
  else()
    set(source ${SHADER_SRC})
    set(depends ${SHADER_PARTS})
  endif()
  # haloMainHalf is haloMain built for half precision; the Fast ones are for performance mode.
  set(function ${entry})
  set(defines "")
  if(entry STREQUAL "haloMainHalf")
    set(function haloMain)
    set(defines -DENABLE_HALF_PRECISION)
  elseif(entry MATCHES "^(.+)Fast$")
    set(function ${CMAKE_MATCH_1})
    set(defines -DENABLE_PERFORMANCE_MODE)
  endif()
  add_custom_command(
    OUTPUT ${out}
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/shaders"
    COMMAND ${SLANGC} ${source} -target spirv -stage ${stage} -entry ${function} ${defines} ${SHADER_BINDINGS} -o ${out}
    DEPENDS ${depends}
    VERBATIM)
  list(APPEND SHADER_OUT ${out})
endforeach()
# SOURCES only lists the files in the IDE's project.
add_custom_target(shaders DEPENDS ${SHADER_OUT} SOURCES ${SHADER_PARTS} ${OVERLAY_SRC})
source_group(TREE "${CMAKE_SOURCE_DIR}" FILES ${SHADER_PARTS} ${OVERLAY_SRC})
add_dependencies(crt-me-app shaders)

add_custom_command(TARGET crt-me-app POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_BINARY_DIR}/shaders" "$<TARGET_FILE_DIR:crt-me-app>/shaders"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/room" "$<TARGET_FILE_DIR:crt-me-app>/room"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/units" "$<TARGET_FILE_DIR:crt-me-app>/units"
  VERBATIM)
