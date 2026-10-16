cmake_minimum_required(VERSION 3.25)
project(Facet VERSION 0.6.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(manifold REQUIRED)

# ---- geometry kernel (no UI): the part that holds the IP ----
add_library(facet_core STATIC
  src/core/data.cpp
  src/core/solid.cpp
  src/core/gems.cpp
  src/core/graph.cpp
  src/core/builder_util.cpp
  src/core/builders.cpp
  src/core/builders_ring.cpp
  src/core/builders_curves.cpp
  src/core/builders_gems.cpp
  src/core/builders_settings.cpp
  src/core/builders_findings.cpp
  src/core/builders_solids.cpp
  src/core/builders_transform.cpp
  src/core/builders_model.cpp
  src/core/builders_more.cpp
  src/core/handles.cpp
  src/core/analysis.cpp)
target_include_directories(facet_core PUBLIC src)
target_link_libraries(facet_core PUBLIC manifold::manifold)

add_executable(core_test tests/core_test.cpp)
target_link_libraries(core_test PRIVATE facet_core)
enable_testing()
add_test(NAME core COMMAND core_test)

# ---- desktop app (Qt 6: Metal on macOS, Direct3D on Windows) ----
find_package(Qt6 REQUIRED COMPONENTS Widgets Gui Concurrent ShaderTools Svg PrintSupport)
if(Qt6_VERSION VERSION_GREATER_EQUAL 6.9)
  find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)  # its own package from Qt 6.9; part of Gui before that
endif()
qt_standard_project_setup()

# headless checks of the open design: atomic save, file limits, exports match the shown design, close mid-build
qt_add_executable(document_test tests/document_test.cpp src/app/Document.cpp)
target_link_libraries(document_test PRIVATE facet_core Qt6::Core Qt6::Gui Qt6::Concurrent)
add_test(NAME document COMMAND document_test)

set(APP_ICON "")
if(APPLE)
  set(APP_ICON ${CMAKE_BINARY_DIR}/Facet.icns)
  add_custom_command(OUTPUT ${APP_ICON}
    COMMAND ${CMAKE_SOURCE_DIR}/tools/make-icns.sh ${CMAKE_SOURCE_DIR}/build/icon.png ${APP_ICON}
    DEPENDS ${CMAKE_SOURCE_DIR}/build/icon.png)
  set_source_files_properties(${APP_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
endif()

qt_add_executable(Facet MACOSX_BUNDLE WIN32
  src/app/main.cpp
  src/app/Document.cpp
  src/app/Viewport.cpp
  src/app/ScrubField.cpp
  src/app/MainWindow.cpp
  src/app/Icons.cpp
  src/app/GemLibrary.cpp
  src/app/LayersPanel.cpp
  src/app/Ribbon.cpp
  ${APP_ICON})
target_link_libraries(Facet PRIVATE facet_core Qt6::Widgets Qt6::Gui Qt6::GuiPrivate Qt6::Concurrent Qt6::Svg Qt6::PrintSupport)
file(GLOB ICON_SVGS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/app/icons/*.svg)
qt_add_resources(Facet "icons" PREFIX "/" BASE src/app FILES ${ICON_SVGS})
qt_add_shaders(Facet "shaders" PREFIX "/" BASE src/app FILES
  src/app/shaders/mesh.vert src/app/shaders/mesh.frag
  src/app/shaders/line.vert src/app/shaders/line.frag
  src/app/shaders/overlay.vert src/app/shaders/overlay.frag)
set_target_properties(Facet PROPERTIES
  MACOSX_BUNDLE_GUI_IDENTIFIER in.facet.cad
  MACOSX_BUNDLE_BUNDLE_NAME Facet
  MACOSX_BUNDLE_ICON_FILE Facet.icns
  MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
  MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION})
