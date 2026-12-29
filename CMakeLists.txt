cmake_minimum_required(VERSION 3.21)
project(glide VERSION 0.8.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB glide_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM glide_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(glide_core STATIC ${glide_sources})
target_compile_definitions(glide_core PUBLIC GLIDE_VERSION="${PROJECT_VERSION}")
target_include_directories(glide_core PUBLIC src)
target_link_libraries(glide_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus)
target_compile_options(glide_core PUBLIC -Wall -Wextra)

add_executable(glide src/main.cpp src/resources.qrc)
target_link_libraries(glide PRIVATE glide_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(glide_tests tests/glide_tests.cpp src/resources.qrc)
target_link_libraries(glide_tests PRIVATE glide_core Qt6::Test)
add_test(NAME glide_tests COMMAND glide_tests)
add_test(NAME glide_version COMMAND glide --version)
set_tests_properties(glide_version PROPERTIES PASS_REGULAR_EXPRESSION "^Glide ${PROJECT_VERSION} ")
set_tests_properties(glide_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS glide RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/glide.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/glide.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/glide)

find_package(LayerShellQt REQUIRED)
set(pointer_xml ${CMAKE_CURRENT_SOURCE_DIR}/protocol/wlr-virtual-pointer-unstable-v1.xml)
add_custom_command(OUTPUT pointer.c pointer.h
  COMMAND wayland-scanner private-code ${pointer_xml} pointer.c
  COMMAND wayland-scanner client-header ${pointer_xml} pointer.h
  DEPENDS ${pointer_xml})
target_sources(glide_core PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/pointer.c ${CMAKE_CURRENT_BINARY_DIR}/pointer.h)
target_include_directories(glide_core PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(glide_core PUBLIC wayland-client LayerShellQt::Interface)

set(keyboard_xml ${CMAKE_CURRENT_SOURCE_DIR}/protocol/virtual-keyboard-unstable-v1.xml)
add_custom_command(OUTPUT keyboard.c keyboard.h
  COMMAND wayland-scanner private-code ${keyboard_xml} keyboard.c
  COMMAND wayland-scanner client-header ${keyboard_xml} keyboard.h
  DEPENDS ${keyboard_xml})
target_sources(glide_core PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/keyboard.c ${CMAKE_CURRENT_BINARY_DIR}/keyboard.h)
target_link_libraries(glide_core PUBLIC xkbcommon)
find_library(WHISPER_LIBRARY whisper REQUIRED)
target_link_libraries(glide_core PUBLIC ${WHISPER_LIBRARY} ggml)
add_executable(glide_input_test EXCLUDE_FROM_ALL tests/input.cpp)
target_link_libraries(glide_input_test PRIVATE glide_core)
add_executable(glide_probe EXCLUDE_FROM_ALL tests/probe.cpp)
target_link_libraries(glide_probe PRIVATE glide_core)
add_executable(glide_focus_test EXCLUDE_FROM_ALL src/main.cpp tests/live_focus.cpp src/resources.qrc)
target_link_libraries(glide_focus_test PRIVATE glide_core)
add_executable(glide_listen EXCLUDE_FROM_ALL tests/listen.cpp)
target_link_libraries(glide_listen PRIVATE glide_core)
add_executable(glide_dialog EXCLUDE_FROM_ALL tests/dialog.cpp src/resources.qrc)
target_link_libraries(glide_dialog PRIVATE glide_core)

# Use the C ABI so the upstream SDK can run with the system C++ standard library.
set(sherpa "${CMAKE_CURRENT_SOURCE_DIR}/build/sherpa-2.0.4")
if(NOT EXISTS "${sherpa}/include/sherpa-onnx/c-api/c-api.h")
  message(FATAL_ERROR "Run bin/speech runtime first to prepare the pinned sherpa-onnx SDK.")
endif()
target_include_directories(glide_core PRIVATE "${sherpa}/include")
target_link_libraries(glide_core PUBLIC "${sherpa}/lib/libsherpa-onnx-c-api.so")
set_target_properties(glide PROPERTIES INSTALL_RPATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}/glide")
install(FILES "${sherpa}/lib/libsherpa-onnx-c-api.so" "${sherpa}/lib/libonnxruntime.so"
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/glide)

add_executable(glide_speed EXCLUDE_FROM_ALL tests/speed.cpp)
target_link_libraries(glide_speed PRIVATE glide_core)
