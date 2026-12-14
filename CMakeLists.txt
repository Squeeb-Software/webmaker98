# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Libre Life
cmake_minimum_required(VERSION 3.16)
# The version lives in VERSION (for example 2.0.0 or 2.1.0-beta.1); packaging/release.sh sets it.
file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/VERSION WM_VERSION LIMIT_COUNT 1)
string(REGEX MATCH "^[0-9]+\\.[0-9]+\\.[0-9]+" WM_VERSION_NUMBER "${WM_VERSION}")
project(webmaker98 VERSION ${WM_VERSION_NUMBER} LANGUAGES C CXX)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/VERSION)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)
pkg_check_modules(CORE REQUIRED IMPORTED_TARGET
  glib-2.0 gio-2.0 gdk-pixbuf-2.0 freetype2 fontconfig libwebpdemux libsoup-3.0)
pkg_check_modules(GTK REQUIRED IMPORTED_TARGET gtk+-3.0)

configure_file(src/version.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/version.h @ONLY)

# Everything that doesn't need a display: the project model, the graphics and the site exporter.
file(GLOB CORE_SOURCES CONFIGURE_DEPENDS src/core/*.cpp src/site/*.cpp)
add_library(wmcore STATIC ${CORE_SOURCES})
target_include_directories(wmcore PUBLIC src ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(wmcore PUBLIC PkgConfig::CORE Threads::Threads)
target_compile_options(wmcore PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-dangling-reference)

file(GLOB GUI_SOURCES CONFIGURE_DEPENDS src/gui/*.cpp)
add_executable(webmaker98 src/main.cpp ${GUI_SOURCES})
target_link_libraries(webmaker98 PRIVATE wmcore PkgConfig::GTK)
target_compile_options(webmaker98 PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-dangling-reference
                                          -Wno-deprecated-declarations)

# ---- tests (ctest): 2.x must open, save and export projects exactly as 1.x did
include(CTest)
if(BUILD_TESTING)
  add_executable(test_compat tests/test_compat.cpp)
  target_link_libraries(test_compat PRIVATE wmcore)
  target_compile_definitions(test_compat PRIVATE WM_TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests")
  target_compile_options(test_compat PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-dangling-reference)
  file(GLOB TEST_PROJECTS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/data/projects/*.wm98)
  foreach(project ${TEST_PROJECTS})
    get_filename_component(name ${project} NAME_WE)
    add_test(NAME compat-${name} COMMAND test_compat ${name})
  endforeach()

  # the command line, without a display
  add_test(NAME cli-version COMMAND webmaker98 --version)
  set_tests_properties(cli-version PROPERTIES PASS_REGULAR_EXPRESSION "^WebMaker 98 ${WM_VERSION}\n$")
  add_test(NAME cli-export-sample COMMAND webmaker98 --export-sample ${CMAKE_CURRENT_BINARY_DIR}/test-sample)
  set_tests_properties(cli-export-sample PROPERTIES PASS_REGULAR_EXPRESSION "1 page\\(s\\) written")
  add_test(NAME cli-export-old-project
           COMMAND webmaker98 --export ${CMAKE_CURRENT_SOURCE_DIR}/tests/data/projects/old-minimal.wm98
                   ${CMAKE_CURRENT_BINARY_DIR}/test-old)
  set_tests_properties(cli-export-old-project PROPERTIES PASS_REGULAR_EXPRESSION "2 page\\(s\\) written")
  add_test(NAME cli-bad-file COMMAND webmaker98 --export ${CMAKE_CURRENT_SOURCE_DIR}/README.md
                                     ${CMAKE_CURRENT_BINARY_DIR}/test-bad)
  set_tests_properties(cli-bad-file PROPERTIES WILL_FAIL TRUE)
endif()

# The app icon is the toolbox's spinning globe, drawn by the program itself.
set(ICON_SIZES 32 48 64 128 256)
set(ICON_FILES)
foreach(size ${ICON_SIZES})
  set(icon ${CMAKE_CURRENT_BINARY_DIR}/icons/${size}x${size}/apps/webmaker98.png)
  add_custom_command(OUTPUT ${icon}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/icons/${size}x${size}/apps
    COMMAND webmaker98 --icon ${size} ${icon}
    DEPENDS webmaker98 VERBATIM)
  list(APPEND ICON_FILES ${icon})
  install(FILES ${icon} DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps)
endforeach()
add_custom_target(icons ALL DEPENDS ${ICON_FILES})

install(TARGETS webmaker98 RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES packaging/webmaker98.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES packaging/webmaker98.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/mime/packages)
install(FILES README.md DESTINATION ${CMAKE_INSTALL_DOCDIR})
