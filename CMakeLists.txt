cmake_minimum_required(VERSION 3.16)
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()
project(eidobrot-viewer VERSION 0.1.0 DESCRIPTION "Viewer and image generator for fractal recipes" HOMEPAGE_URL "https://github.com/jevargas-m/eidobrot-viewer" LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
option(VIEWER_UI "Build viewer, with its window. OFF builds only viewer-min, without Dear ImGui" ON)
option(VIEWER_GPU "Use the GPU, through GLFW. OFF builds only viewer-min for the CPU, with no outside libraries" ON)
option(VIEWER_NATIVE "Use everything this CPU has: faster, but the program may not open on another computer" OFF)

find_package(Threads REQUIRED)
if(MSVC)
  set(WARNINGS /utf-8 /W4)
else()
  set(WARNINGS -Wall -Wextra)
endif()

# The test mode's recipes, and the logo, are built into the program
file(READ examples/classic.json CLASSIC)
file(READ examples/tricorn.json TRICORN)
file(READ assets/logo.json LOGO)
file(CONFIGURE OUTPUT examples.hpp CONTENT "#pragma once
static const char EXAMPLE_CLASSIC[] = R\"json(@CLASSIC@)json\";
static const char EXAMPLE_TRICORN[] = R\"json(@TRICORN@)json\";
static const char EXAMPLE_LOGO[] = R\"json(@LOGO@)json\";
" @ONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS examples/classic.json examples/tricorn.json assets/logo.json)

add_library(core STATIC core/json.cpp core/recipe.cpp core/drawing.cpp core/regions.cpp core/tracer_cpu.cpp)
# The port: who walks the orbits on this platform's GPU. See ports/README.md
if(APPLE AND VIEWER_GPU)
  target_sources(core PRIVATE ports/macos/tracer_metal.mm)
  set_source_files_properties(ports/macos/tracer_metal.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
  target_compile_definitions(core PUBLIC VIEWER_METAL)
  target_link_libraries(core PUBLIC "-framework Foundation" "-framework Metal")
else()
  target_sources(core PRIVATE ports/linux/tracer_opengl.cpp)     # Windows shares it. Without a GPU, it is built and never chosen
endif()
target_include_directories(core PUBLIC core ${CMAKE_CURRENT_BINARY_DIR})
target_compile_definitions(core PUBLIC VIEWER_VERSION="${PROJECT_VERSION}")
target_link_libraries(core PUBLIC Threads::Threads)
target_compile_options(core PRIVATE ${WARNINGS})
if(VIEWER_NATIVE AND NOT MSVC)
  target_compile_options(core PRIVATE -march=native)
endif()

# viewer-min: the whole program, from the terminal. What both programs share is in `cli`
add_library(cli STATIC app/cli.cpp app/machine.cpp)
target_link_libraries(cli PUBLIC core)
target_compile_options(cli PRIVATE ${WARNINGS})
if(VIEWER_GPU)
  include(FetchContent)
  set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
  # On Wayland it runs through XWayland, so the X11 headers are enough to build
  set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(glfw URL https://github.com/glfw/glfw/releases/download/3.4/glfw-3.4.zip
    URL_HASH SHA256=b5ec004b2712fd08e8861dc271428f048775200a2df719ccf575143ba749a3e9)
  FetchContent_MakeAvailable(glfw)
  target_sources(cli PRIVATE app/context_glfw.cpp)
  target_link_libraries(cli PUBLIC glfw)
else()
  target_sources(cli PRIVATE app/context_none.cpp)
endif()
add_executable(viewer-min app/min.cpp)
target_link_libraries(viewer-min PRIVATE cli)

# viewer: the same, plus the window
if(VIEWER_UI AND VIEWER_GPU)
  FetchContent_Declare(imgui URL https://github.com/ocornut/imgui/archive/refs/tags/v1.92.5.tar.gz
    URL_HASH SHA256=0eb50fe9aeba1a51f96b5843c7f630a32ed2e9362d693c61b87e4fa870cf826d)
  FetchContent_MakeAvailable(imgui)
  add_library(imgui STATIC ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
  target_include_directories(imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
  target_link_libraries(imgui PUBLIC glfw ${CMAKE_DL_LIBS})
  target_compile_definitions(imgui PRIVATE GLFW_INCLUDE_NONE)        # no OpenGL headers needed
  if(WIN32)
    target_link_libraries(imgui PUBLIC opengl32)
  elseif(APPLE)
    target_link_libraries(imgui PUBLIC "-framework OpenGL")
  endif()
  add_executable(viewer app/main.cpp app/window.cpp)
  target_link_libraries(viewer PRIVATE cli imgui)
  target_compile_options(viewer PRIVATE ${WARNINGS})
endif()

enable_testing()
add_executable(tests tests/tests.cpp)
target_link_libraries(tests PRIVATE core)
target_compile_options(tests PRIVATE ${WARNINGS})
add_test(NAME core COMMAND tests ${CMAKE_CURRENT_SOURCE_DIR}/spec/test-vectors.json)
add_test(NAME viewer-min COMMAND viewer-min ${CMAKE_CURRENT_SOURCE_DIR}/examples/tricorn.json --engine cpu --size 96 --quality 2 --save min.png)
add_test(NAME orbit-regions COMMAND viewer-min ${CMAKE_CURRENT_SOURCE_DIR}/examples/eyes.json --size 96 --save regions.png)
add_test(NAME transparent COMMAND viewer-min ${CMAKE_CURRENT_SOURCE_DIR}/examples/eidobrot.json --size 96 --transparent --save transparent.png)
add_test(NAME logo COMMAND viewer-min --logo --size 96 --save logo.png)

# Only what this repository builds: not the headers and libraries of GLFW and ImGui
include(GNUInstallDirs)
install(TARGETS viewer-min RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(TARGET viewer)
  install(TARGETS viewer RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
