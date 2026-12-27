cmake_minimum_required(VERSION 3.25)
project(holonight-files VERSION 0.1.0 LANGUAGES CXX)

# Installed QML providers follow the standard CMake prefix search path.
set(_qml_prefixes ${CMAKE_PREFIX_PATH})
if(DEFINED ENV{CMAKE_PREFIX_PATH})
  string(REPLACE ":" ";" _prefix_environment "$ENV{CMAKE_PREFIX_PATH}")
  list(APPEND _qml_prefixes ${_prefix_environment})
endif()
foreach(_prefix IN LISTS _qml_prefixes)
  if(IS_DIRECTORY "${_prefix}/lib/qt6/qml")
    list(APPEND QML_IMPORT_PATH "${_prefix}/lib/qt6/qml")
  endif()
endforeach()
if(DEFINED ENV{QML_IMPORT_PATH})
  string(REPLACE ":" ";" _qml_environment "$ENV{QML_IMPORT_PATH}")
  list(APPEND QML_IMPORT_PATH ${_qml_environment})
endif()
list(REMOVE_DUPLICATES QML_IMPORT_PATH)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# Hand-written sources stay warning-free on GCC and Clang; acceptance builds with
# CMAKE_COMPILE_WARNING_AS_ERROR=ON. Code generated from QML trips -Wconversion and
# -Wuseless-cast, so those stay off. Designated initializers deliberately rely on member
# defaults, which -Wmissing-field-initializers would reject.
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  add_compile_options(
    -Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Woverloaded-virtual -Wcast-align
    -Wold-style-cast -Wsign-conversion -Wnull-dereference -Wdouble-promotion -Wimplicit-fallthrough
    -Wno-missing-field-initializers)
endif()
include(GNUInstallDirs)
# Presets/tasks supply development defaults; explicit caller paths are authoritative.
set(FILES_RUNTIME_QML_PATH "${QML_IMPORT_PATH}")
string(REPLACE ";" ":" FILES_RUNTIME_QML_PATH "${FILES_RUNTIME_QML_PATH}")
option(BUILD_FILES_APP "Build hn-files and application regressions" ON)
option(BUILD_TESTING "Build tests" OFF)
find_package(Qt6 6.11 REQUIRED COMPONENTS Core)
qt_standard_project_setup(REQUIRES 6.11)
find_package(HolonightFileBrowser CONFIG REQUIRED COMPONENTS Core Quick Search Storage Preview PreviewQuick Markdown)
if(BUILD_FILES_APP)
  find_package(Qt6 6.11 REQUIRED COMPONENTS Gui Quick Qml QuickControls2 Svg)
  find_package(HoloNightConfig CONFIG REQUIRED)
  find_package(HolonightQt CONFIG REQUIRED)
  find_package(HolonightTrash CONFIG REQUIRED)
  find_package(tomlplusplus 3.4 CONFIG REQUIRED)
  find_package(PkgConfig REQUIRED)
  find_package(HolonightImages CONFIG REQUIRED)
  find_package(HolonightThumbnails CONFIG REQUIRED)
  find_package(HolonightSearch CONFIG REQUIRED)
  find_package(HoloNightSystemServices CONFIG REQUIRED COMPONENTS Storage)
  find_package(QMarkdown 1.18 CONFIG REQUIRED)
  get_target_property(_qmarkdown_type QMarkdown::QMarkdown TYPE)
  if(NOT _qmarkdown_type STREQUAL "SHARED_LIBRARY")
    message(FATAL_ERROR "Files requires an installed shared QMarkdown provider (BUILD_SHARED_LIBS=ON).")
  endif()
  foreach(_metadata QMarkdown/qmldir QMarkdown/QMarkdown.qmltypes QMarkdown/Private/qmldir)
    if(NOT EXISTS "${QMarkdown_QML_IMPORT_PATH}/${_metadata}")
      message(FATAL_ERROR "Installed QMarkdown is missing QML metadata: ${_metadata}")
    endif()
  endforeach()
  list(APPEND QML_IMPORT_PATH "${QMarkdown_QML_IMPORT_PATH}")
  list(REMOVE_DUPLICATES QML_IMPORT_PATH)
  set(QML_IMPORT_PATH "${QML_IMPORT_PATH}" CACHE STRING "Installed QML provider import paths" FORCE)
  set(FILES_RUNTIME_QML_PATH "${QML_IMPORT_PATH}")
  string(REPLACE ";" ":" FILES_RUNTIME_QML_PATH "${FILES_RUNTIME_QML_PATH}")
  add_subdirectory(apps/files)
endif()
if(BUILD_TESTING)
  enable_testing()
  find_package(Qt6 6.11 REQUIRED COMPONENTS Test)
  find_package(GTest 1.14 CONFIG REQUIRED)
  if(BUILD_FILES_APP)
    add_subdirectory(tests)
  endif()
endif()
install(FILES LICENSE LICENSES/GPL-3.0-or-later.txt DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/${PROJECT_NAME})
if(BUILD_FILES_APP)
  install(FILES packaging/org.holonight.Files.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES packaging/org.holonight.Files.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
endif()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_custom_target(format COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/scripts/format-sources.py" VERBATIM)
add_custom_target(format-check COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/scripts/format-sources.py" --check VERBATIM)
add_custom_target(qml-import-check COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/scripts/check-qml-import-policy.py" VERBATIM)
if(BUILD_FILES_APP)
  add_custom_target(qmltypes-check COMMAND bash "${CMAKE_SOURCE_DIR}/scripts/check-qmltypes.sh" "${CMAKE_BINARY_DIR}" DEPENDS hn-files VERBATIM)
  add_custom_target(qml-lint DEPENDS hn-files_qmllint)
endif()
# Use the same direct compilation-database check as task tidy.
add_custom_target(tidy
  COMMAND python3 "${CMAKE_CURRENT_SOURCE_DIR}/scripts/quality.py" tidy --build "${CMAKE_BINARY_DIR}"
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
  VERBATIM
)

option(FILES_TRANSLATIONS "Enable Files catalog maintenance with Qt LinguistTools" OFF)
if(FILES_TRANSLATIONS)
  find_package(Qt6 6.11 REQUIRED COMPONENTS LinguistTools)
  file(GLOB_RECURSE _translation_sources CONFIGURE_DEPENDS RELATIVE "${CMAKE_SOURCE_DIR}"
    "apps/files/*.cpp" "apps/files/*.h" "apps/files/*.qml")
  set(_template "${CMAKE_SOURCE_DIR}/translations/hn-files_en.ts")
  set(_extracted "${CMAKE_BINARY_DIR}/hn-files_en.ts")
  add_custom_target(files-extract
    COMMAND "${CMAKE_COMMAND}" -E rm -f "${_extracted}"
    COMMAND Qt6::lupdate -I apps/files -I apps/files/application -I apps/files/settings
      ${_translation_sources} -locations none -no-obsolete -sort-messages
      -source-language en -target-language en -ts "${_extracted}"
    COMMENT "Extracting Files source strings" WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" VERBATIM)
  add_custom_target(translations-update
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${_extracted}" "${_template}"
    DEPENDS files-extract VERBATIM)
  add_custom_target(translations-check
    COMMAND "${CMAKE_COMMAND}" -E compare_files "${_extracted}" "${_template}"
    DEPENDS files-extract VERBATIM)
  file(GLOB _catalogs CONFIGURE_DEPENDS "translations/hn-files_*.ts")
  list(REMOVE_ITEM _catalogs "${_template}")
  if(_catalogs)
    qt_add_lrelease(TS_FILES ${_catalogs} LRELEASE_TARGET translations-compile EXCLUDE_FROM_ALL)
  endif()
endif()
