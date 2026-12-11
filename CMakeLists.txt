# Disk Control: Created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
cmake_minimum_required(VERSION 3.16)
project(disk-control VERSION 0.1.0 LANGUAGES C CXX
        DESCRIPTION "Lightweight disk cleanup app for Deepin and Debian-based desktops")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
include(GNUInstallDirs)

option(DC_QT6       "Build against Qt 6 instead of Qt 5" OFF)
set(DC_DTK "AUTO" CACHE STRING "Use Deepin Tool Kit for native Deepin look (ON/OFF/AUTO)")
option(DC_BUILD_TESTS "Build unit tests" ON)

set(DC_APP_ID      "io.github.realact.DiskControl")
set(DC_POLKIT_ID   "io.github.realact.diskcontrol")
set(DC_HELPER_DIR  "${CMAKE_INSTALL_FULL_LIBEXECDIR}/disk-control")
set(DC_HELPER_PATH "${DC_HELPER_DIR}/disk-control-helper")

# ---- Hardening flags (applied to every target) ---------------------------
add_compile_options(-Wall -Wextra -Wformat=2 -Werror=format-security
                    -fstack-protector-strong -fstack-clash-protection
                    -fno-strict-overflow -fno-delete-null-pointer-checks)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64|i.86")
  add_compile_options(-fcf-protection=full)
endif()
if(NOT CMAKE_BUILD_TYPE STREQUAL "Debug" AND NOT "${CMAKE_CXX_FLAGS} ${CMAKE_C_FLAGS}" MATCHES "_FORTIFY_SOURCE")
  add_compile_definitions(_FORTIFY_SOURCE=2) # distro builds (dpkg-buildflags) bring their own
endif()
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
include(CheckPIESupported)
check_pie_supported()
add_link_options(-Wl,-z,relro -Wl,-z,now -Wl,-z,noexecstack -Wl,--as-needed)

# ---- Qt / DTK ------------------------------------------------------------
if(DC_QT6)
  set(QT_MAJOR 6)
  set(DTK_PREFIX Dtk6)
else()
  set(QT_MAJOR 5)
  set(DTK_PREFIX Dtk)
endif()
find_package(Qt${QT_MAJOR} REQUIRED COMPONENTS Core Gui Widgets DBus Svg LinguistTools)

set(DC_HAVE_DTK OFF)
if(NOT DC_DTK STREQUAL "OFF")
  find_package(${DTK_PREFIX}Widget QUIET)
  if(${DTK_PREFIX}Widget_FOUND)
    set(DC_HAVE_DTK ON)
  elseif(DC_DTK STREQUAL "ON")
    message(FATAL_ERROR "DC_DTK=ON but ${DTK_PREFIX}Widget was not found")
  endif()
endif()
message(STATUS "Disk Control: Qt ${QT_MAJOR}, DTK: ${DC_HAVE_DTK}")

# ---- Core library (no GUI, unit-testable) --------------------------------
add_library(dc_core STATIC
  src/core/format.cpp src/core/format.h
  src/core/fsutil.cpp src/core/fsutil.h
  src/core/safepath.cpp src/core/safepath.h
  src/core/walker.cpp src/core/walker.h
  src/core/junk.cpp src/core/junk.h
  src/core/largefiles.cpp src/core/largefiles.h
  src/core/duplicates.cpp src/core/duplicates.h
  src/core/leftovers.cpp src/core/leftovers.h
  src/core/remover.cpp src/core/remover.h
  src/core/trash.cpp src/core/trash.h
  helper/dc-patterns.h)
target_include_directories(dc_core PUBLIC src helper)
target_link_libraries(dc_core PUBLIC Qt${QT_MAJOR}::Core)

# ---- Application ---------------------------------------------------------
configure_file(src/config.h.in ${CMAKE_CURRENT_BINARY_DIR}/config.h @ONLY)

# ---- Translations (compiled to .qm and embedded as resources) -----------
file(GLOB DC_TS_FILES ${CMAKE_CURRENT_SOURCE_DIR}/translations/*.ts)
set_source_files_properties(${DC_TS_FILES} PROPERTIES OUTPUT_LOCATION ${CMAKE_CURRENT_BINARY_DIR}/i18n)
if(QT_MAJOR EQUAL 6)
  qt6_add_translation(DC_QM_FILES ${DC_TS_FILES})
else()
  qt5_add_translation(DC_QM_FILES ${DC_TS_FILES})
endif()
set(DC_I18N_QRC ${CMAKE_CURRENT_BINARY_DIR}/i18n.qrc)
set(_qrc "<RCC><qresource prefix=\"/i18n\">\n")
foreach(qm ${DC_QM_FILES})
  get_filename_component(_n ${qm} NAME)
  string(APPEND _qrc "  <file alias=\"${_n}\">${qm}</file>\n")
endforeach()
string(APPEND _qrc "</qresource></RCC>\n")
file(WRITE ${DC_I18N_QRC} "${_qrc}")
set_source_files_properties(${DC_I18N_QRC} PROPERTIES SKIP_AUTORCC ON)
# Not AUTORCC: this rule knows the .qm files must be compiled first.
if(QT_MAJOR EQUAL 6)
  qt6_add_resources(DC_I18N_SRC ${DC_I18N_QRC})
else()
  qt5_add_resources(DC_I18N_SRC ${DC_I18N_QRC})
endif()

add_executable(disk-control
  src/main.cpp
  src/controller.cpp src/controller.h
  src/settings.cpp src/settings.h
  src/theme.cpp src/theme.h
  src/appicon.cpp src/appicon.h
  src/privileged.cpp src/privileged.h
  src/sisterapp.cpp src/sisterapp.h
  src/notifier.cpp src/notifier.h
  src/autostart.cpp src/autostart.h
  src/task.cpp src/task.h
  src/ui/mainwindow.cpp src/ui/mainwindow.h
  src/ui/overviewpage.cpp src/ui/overviewpage.h
  src/ui/junkpage.cpp src/ui/junkpage.h
  src/ui/largefilespage.cpp src/ui/largefilespage.h
  src/ui/duplicatespage.cpp src/ui/duplicatespage.h
  src/ui/leftoverspage.cpp src/ui/leftoverspage.h
  src/ui/toolpage.cpp src/ui/toolpage.h
  src/ui/confirmdialog.cpp src/ui/confirmdialog.h
  src/ui/optionsdialog.cpp src/ui/optionsdialog.h
  src/ui/aboutdialog.cpp src/ui/aboutdialog.h
  src/ui/widgets.cpp src/ui/widgets.h
  data/resources.qrc
  ${DC_I18N_SRC})
target_include_directories(disk-control PRIVATE src ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(disk-control PRIVATE dc_core
  Qt${QT_MAJOR}::Widgets Qt${QT_MAJOR}::DBus Qt${QT_MAJOR}::Svg)
if(DC_HAVE_DTK)
  target_compile_definitions(disk-control PRIVATE DC_WITH_DTK=1)
  if(TARGET ${DTK_PREFIX}::Widget)
    target_link_libraries(disk-control PRIVATE ${DTK_PREFIX}::Widget)
  else() # older DTK 5 releases only export variables
    target_include_directories(disk-control PRIVATE ${${DTK_PREFIX}Widget_INCLUDE_DIRS})
    target_link_libraries(disk-control PRIVATE ${${DTK_PREFIX}Widget_LIBRARIES})
  endif()
endif()

# ---- Privileged helper (plain C, no Qt, run only through pkexec) ---------
add_executable(disk-control-helper helper/disk-control-helper.c helper/dc-patterns.h)
set_target_properties(disk-control-helper PROPERTIES AUTOMOC OFF AUTORCC OFF LINKER_LANGUAGE C)

# ---- Install -------------------------------------------------------------
install(TARGETS disk-control RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(TARGETS disk-control-helper RUNTIME DESTINATION ${DC_HELPER_DIR}
        PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
configure_file(data/${DC_POLKIT_ID}.policy.in ${CMAKE_CURRENT_BINARY_DIR}/${DC_POLKIT_ID}.policy @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${DC_POLKIT_ID}.policy
        DESTINATION ${CMAKE_INSTALL_DATADIR}/polkit-1/actions)
install(FILES data/${DC_APP_ID}.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/disk-control.1 DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)
install(FILES data/${DC_APP_ID}.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES data/icons/disk-control.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps RENAME ${DC_APP_ID}.svg)

if(DC_BUILD_TESTS)
  enable_testing()
  find_package(Qt${QT_MAJOR} REQUIRED COMPONENTS Test)
  add_executable(test_core tests/test_core.cpp)
  target_link_libraries(test_core PRIVATE dc_core Qt${QT_MAJOR}::Test)
  add_test(NAME core COMMAND test_core)
  add_test(NAME helper COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_helper.sh $<TARGET_FILE:disk-control-helper>)
endif()
