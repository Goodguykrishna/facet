cmake_minimum_required(VERSION 3.25)
project(Facet VERSION 0.7.0 LANGUAGES C CXX)
if(APPLE)
  enable_language(OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(manifold REQUIRED)

# ---- zip / deflate for 3MF (third_party/miniz, MIT): in-memory only ----
add_library(miniz STATIC third_party/miniz/miniz.c)
target_include_directories(miniz PUBLIC third_party/miniz)
target_compile_definitions(miniz PUBLIC MINIZ_NO_STDIO MINIZ_NO_TIME MINIZ_NO_ZLIB_COMPATIBLE_NAMES)
set_target_properties(miniz PROPERTIES POSITION_INDEPENDENT_CODE ON)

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
  src/core/builders_annot.cpp
  src/core/builders_mesh.cpp
  src/core/builders_curves2.cpp
  src/core/handles.cpp
  src/core/analysis.cpp
  src/core/exchange.cpp
  src/core/exchange3dm.cpp
  src/render/Tracer.cpp)
target_include_directories(facet_core PUBLIC src)
target_link_libraries(facet_core PUBLIC manifold::manifold PRIVATE miniz)
# Rhino .3dm (openNURBS, MIT) when its source is in third_party/opennurbs (CI clones a pinned commit)
set(FACET_OPENNURBS_DIR ${CMAKE_SOURCE_DIR}/third_party/opennurbs)
if(EXISTS ${FACET_OPENNURBS_DIR}/opennurbs_public.h)
  add_subdirectory(${FACET_OPENNURBS_DIR} ${CMAKE_BINARY_DIR}/opennurbs EXCLUDE_FROM_ALL)
  target_include_directories(facet_core PRIVATE ${FACET_OPENNURBS_DIR})
  target_compile_definitions(facet_core PRIVATE FACET_HAVE_OPENNURBS)
  target_link_libraries(facet_core PRIVATE opennurbsStatic)
  message(STATUS "Facet: .3dm support from ${FACET_OPENNURBS_DIR}")
else()
  message(STATUS "Facet: no third_party/opennurbs, .3dm export disabled")
endif()

add_executable(core_test tests/core_test.cpp)
target_link_libraries(core_test PRIVATE facet_core miniz)
target_compile_definitions(core_test PRIVATE FACET_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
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

# A development build calls itself "Facet Dev" with its own id, so it is never mistaken for the installed Facet in
# Launchpad / Spotlight (macOS registers every app that runs). tools/package-mac.sh and CI package the real name.
option(FACET_DEV_BUNDLE "Name the app Facet Dev (development builds)" OFF)
if(FACET_DEV_BUNDLE)
  set(FACET_BUNDLE_NAME "Facet Dev")
  set(FACET_BUNDLE_ID in.facet.cad.dev)
else()
  set(FACET_BUNDLE_NAME Facet)
  set(FACET_BUNDLE_ID in.facet.cad)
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
  src/app/ProductionPanel.cpp
  src/app/Areas.cpp
  src/app/BlenderUI.cpp
  src/app/MainWindowBlender.cpp
  src/app/LiveRender.cpp
  src/app/RenderStudio.cpp
  src/app/MainWindowKeys.cpp
  $<$<PLATFORM_ID:Darwin>:src/app/QuietMac.mm>
  src/app/Perf.cpp
  src/app/Ribbon.cpp
  src/app/Panels.cpp
  src/app/Preferences.cpp
  src/app/RenderWindow.cpp
  src/app/IconMaker.cpp
  ${APP_ICON})
if(WIN32)
  target_sources(Facet PRIVATE src/app/facet.rc)  # the logo as the .exe icon
  target_link_libraries(Facet PRIVATE psapi)      # memory figures for --perf
endif()
if(APPLE)
  target_link_libraries(Facet PRIVATE "-framework AppKit")
endif()
target_compile_definitions(Facet PRIVATE FACET_VERSION="${PROJECT_VERSION}")
target_link_libraries(Facet PRIVATE facet_core Qt6::Widgets Qt6::Gui Qt6::GuiPrivate Qt6::Concurrent Qt6::Svg Qt6::PrintSupport)
file(GLOB ICON_SVGS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/app/icons/*.svg)
qt_add_resources(Facet "icons" PREFIX "/" BASE src/app FILES ${ICON_SVGS})
qt_add_resources(Facet "docs" PREFIX "/" BASE src/app FILES src/app/guide.html src/app/splash.png)  # splash: a Facet ring rendered by Facet
file(GLOB ICON_PNGS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/app/icons3d/*.png)  # rendered by Facet --icons
qt_add_resources(Facet "icons3d" PREFIX "/" BASE src/app FILES ${ICON_PNGS})
qt_add_shaders(Facet "shaders" PREFIX "/" BASE src/app FILES
  src/app/shaders/mesh.vert src/app/shaders/mesh.frag
  src/app/shaders/line.vert src/app/shaders/line.frag
  src/app/shaders/overlay.vert src/app/shaders/overlay.frag)
set_target_properties(Facet PROPERTIES
  MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/cmake/Info.plist.in  # declares .facet documents
  MACOSX_BUNDLE_GUI_IDENTIFIER ${FACET_BUNDLE_ID}
  MACOSX_BUNDLE_BUNDLE_NAME ${FACET_BUNDLE_NAME}
  MACOSX_BUNDLE_ICON_FILE Facet.icns
  MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
  MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION})

# ---- install and packages: macOS .dmg and Windows installer, with Qt deployed inside ----
# (Linux is a developer platform only: its deployment would copy system libraries such as glibc)
if(APPLE OR WIN32)
include(GNUInstallDirs)
install(TARGETS Facet BUNDLE DESTINATION . RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
qt_generate_deploy_app_script(TARGET Facet OUTPUT_SCRIPT FACET_DEPLOY_SCRIPT NO_UNSUPPORTED_PLATFORM_ERROR)
install(SCRIPT ${FACET_DEPLOY_SCRIPT})
if(APPLE)
  # deployment rewrites the binaries; Apple silicon runs nothing unsigned, so sign the finished bundle (ad hoc until a
  # Developer ID certificate is available: see REQUIREMENTS.md D5)
  install(CODE "execute_process(COMMAND codesign --force --deep --sign - \"\${CMAKE_INSTALL_PREFIX}/Facet.app\" COMMAND_ERROR_IS_FATAL ANY)")
endif()
if(WIN32)
  set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${CMAKE_INSTALL_BINDIR})  # MSVC runtime beside Facet.exe
  include(InstallRequiredSystemLibraries)
endif()

set(CPACK_PACKAGE_NAME Facet)
set(CPACK_PACKAGE_VENDOR Facet)
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Parametric jewellery CAD")
set(CPACK_PACKAGE_INSTALL_DIRECTORY Facet)
set(CPACK_PACKAGE_EXECUTABLES Facet Facet)
if(APPLE)
  set(CPACK_GENERATOR DragNDrop)
  set(CPACK_DMG_VOLUME_NAME Facet)
  set(CPACK_PACKAGE_FILE_NAME Facet-${PROJECT_VERSION}-macOS)
elseif(WIN32)
  set(CPACK_GENERATOR NSIS)
  set(CPACK_PACKAGE_FILE_NAME Facet-${PROJECT_VERSION}-Windows-x64)
  set(CPACK_NSIS_PACKAGE_NAME Facet)
  set(CPACK_NSIS_MUI_ICON ${CMAKE_SOURCE_DIR}/src/app/facet.ico)
  set(CPACK_NSIS_MUI_UNIICON ${CMAKE_SOURCE_DIR}/src/app/facet.ico)
  set(CPACK_NSIS_INSTALLED_ICON_NAME "bin\\\\Facet.exe")
  set(CPACK_CREATE_DESKTOP_LINKS Facet)                # desktop shortcut as well as the Start menu entry
  # A unique registry key: the default ("Facet", from the install directory) collided on a tester's PC with another
  # product registered as "Facet", and the installer offered to uninstall *that* program.
  set(CPACK_PACKAGE_INSTALL_REGISTRY_KEY "FacetJewelleryCAD")
  set(CPACK_PACKAGE_INSTALL_DIRECTORY "Facet Jewellery CAD")
  set(CPACK_NSIS_DISPLAY_NAME "Facet Jewellery CAD")
  set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)  # installing a new version replaces the old one
  # .facet opens in Facet; removed again on uninstall. (Backslashes and quotes are escaped twice: CMake, then CPack.)
  set(CPACK_NSIS_EXTRA_INSTALL_COMMANDS "
    WriteRegStr HKCR '.facet' '' 'FacetJewelleryCAD.Design'
    WriteRegStr HKCR 'FacetJewelleryCAD.Design' '' 'Facet design'
    WriteRegStr HKCR 'FacetJewelleryCAD.Design\\\\DefaultIcon' '' '$INSTDIR\\\\bin\\\\Facet.exe,0'
    WriteRegStr HKCR 'FacetJewelleryCAD.Design\\\\shell\\\\open\\\\command' '' '\\\"$INSTDIR\\\\bin\\\\Facet.exe\\\" \\\"%1\\\"'
    System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
  ")
  set(CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS "
    ReadRegStr $0 HKCR '.facet' ''
    StrCmp $0 'FacetJewelleryCAD.Design' 0 +2
    DeleteRegKey HKCR '.facet'
    DeleteRegKey HKCR 'FacetJewelleryCAD.Design'
    System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
  ")
endif()
include(CPack)
endif()
