find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_files_application(files-smoke file_drop_test.cpp smoke.cpp separator_window_test.cpp size_format_test.cpp inspection_helpers_test.cpp directory_model_test.cpp directory_proxy_model_test.cpp
  drive_icon_test.cpp devices_model_test.cpp storage_policy_test.cpp capacity_probe_test.cpp sidebar_navigator_test.cpp
  directory_controller_test.cpp directory_performance_test.cpp initial_directory_test.cpp
  thumbnail_service_test.cpp exif_reader_test.cpp text_preview_service_test.cpp preview_service_test.cpp
  preview_consumer_dpr_test.cpp grid_thumbnail_test.cpp quick_look_presentation_model_test.cpp preview_integration_test.cpp preview_decode_limits_test.cpp preview_stress_test.cpp preview_performance_test.cpp
  name_validator_test.cpp path_finder_test.cpp path_index_store_test.cpp search_exclusion_test.cpp vim_mode_controller_test.cpp
  clipboard_register_test.cpp file_operation_service_test.cpp trash_service_test.cpp
  task_manager_test.cpp directory_controller_file_ops_test.cpp icon_name_resolver_test.cpp icon_image_provider_test.cpp
  jump_list_test.cpp history_navigation_window_test.cpp places_model_test.cpp places_window_test.cpp
  warning_sink_test.cpp xdg_paths_test.cpp toml_document_test.cpp settings_registry_test.cpp app_settings_test.cpp files_preferences_test.cpp
  location_classifier_test.cpp state_store_test.cpp last_location_tracker_test.cpp user_dirs_parser_test.cpp
  bookmark_store_test.cpp place_availability_checker_test.cpp place_list_test.cpp)
find_package(Qt6 REQUIRED COMPONENTS OpenGL)
pkg_check_modules(EXIF REQUIRED IMPORTED_TARGET libexif)
target_link_libraries(files-smoke PRIVATE Qt6::Test Qt6::OpenGL GTest::gtest PkgConfig::EXIF)

qt_add_executable(files-finder-benchmark path_finder_benchmark.cpp
  ../apps/files/browsing/path_finder_model.cpp ../apps/files/browsing/path_finder_model.h
  ../apps/files/browsing/path_index_store.cpp
  ../apps/files/settings/general_settings.cpp ../apps/files/settings/settings_registry.cpp
  ../apps/files/settings/toml_document.cpp ../apps/files/settings/warning_sink.cpp
  ../apps/files/settings/xdg_paths.cpp)
target_include_directories(files-finder-benchmark PRIVATE ../apps/files ../apps/files/browsing)
target_link_libraries(files-finder-benchmark PRIVATE HolonightFileBrowser::Search Qt6::Test tomlplusplus::tomlplusplus)
set_target_properties(files-finder-benchmark PROPERTIES QT_QML_MODULE_NO_IMPORT_SCAN TRUE)
set(FILES_TEST_IMAGE_RUNTIME "" CACHE PATH "Explicit runtime for native preview presentation regressions")
target_compile_definitions(files-smoke PRIVATE FILES_TEST_IMAGE_RUNTIME="${FILES_TEST_IMAGE_RUNTIME}" FILES_FIXTURE_DIR="${CMAKE_CURRENT_BINARY_DIR}/fixtures/files"
  FILES_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME files-smoke COMMAND ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}/scripts/test-lane.py" --framework gtest --inventory "${CMAKE_CURRENT_SOURCE_DIR}/lanes.json" --lane portable -- $<TARGET_FILE:files-smoke>)
set_tests_properties(files-smoke PROPERTIES ENVIRONMENT
  "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QML_IMPORT_PATH=${FILES_RUNTIME_QML_PATH}")

add_test(NAME files-smoke-config-isolation COMMAND ${Python3_EXECUTABLE}
  "${PROJECT_SOURCE_DIR}/scripts/check-smoke-config-isolation.py" $<TARGET_FILE:files-smoke>)
set_tests_properties(files-smoke-config-isolation PROPERTIES
  ENVIRONMENT "QML_IMPORT_PATH=${FILES_RUNTIME_QML_PATH}" TIMEOUT 180)

# Enum registration diagnostics must be observed before any other QML loads.
add_test(NAME files-preview-scoped-enums
  COMMAND files-smoke --gtest_filter=Files.PreviewServiceScopedEnumsRemainDistinct)
set_tests_properties(files-preview-scoped-enums PROPERTIES ENVIRONMENT
  "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QML_IMPORT_PATH=${FILES_RUNTIME_QML_PATH}" TIMEOUT 15)

# A fresh headless process prevents earlier rendered tests from hiding copy memory growth.
qt_add_executable(files-memory-benchmark file_operation_memory_test.cpp)
target_link_libraries(files-memory-benchmark PRIVATE files-private GTest::gtest)
add_test(NAME files-memory-benchmark COMMAND files-memory-benchmark)
set_tests_properties(files-memory-benchmark PROPERTIES TIMEOUT 180)
set_target_properties(files-memory-benchmark PROPERTIES QT_QML_MODULE_NO_IMPORT_SCAN TRUE)

# Cross-filesystem-boundary coverage (EXDEV move fallback, per-partition trash directory
# selection, ENOSPC) runs in its own process: it unshares into a fresh user+mount namespace to
# create genuinely distinct filesystems without root (see fs_isolation.h), which must never share
# a process with files-smoke's chmod-000 permission-denied fixtures.
qt_add_executable(files-fsops-smoke cross_filesystem_test.cpp fs_isolation.cpp)
target_link_libraries(files-fsops-smoke PRIVATE files-private GTest::gtest)
add_test(NAME files-fsops-smoke COMMAND files-fsops-smoke)
set_tests_properties(files-fsops-smoke PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)

# T-118/T-119/T-122: a rendered VISUAL-selection trash task needs an executable-owned QML module
# and fs_isolation's real distinct filesystems in the same process. Kept separate
# from both files-smoke (this binary's unshare() would grant CAP_DAC_OVERRIDE over files-smoke's
# chmod-000 permission fixtures) and files-fsops-smoke (no QML/rendering dependency there).
add_files_application(files-fsops-window-smoke window_cross_filesystem_test.cpp fs_isolation.cpp)
target_link_libraries(files-fsops-window-smoke PRIVATE Qt6::Test GTest::gtest)
add_test(NAME files-fsops-window-smoke COMMAND files-fsops-window-smoke)
set_tests_properties(files-fsops-window-smoke PROPERTIES ENVIRONMENT
  "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QML_IMPORT_PATH=${FILES_RUNTIME_QML_PATH}"
  TIMEOUT 60)
set_target_properties(files-fsops-window-smoke PROPERTIES QT_QML_MODULE_NO_IMPORT_SCAN TRUE)

add_test(NAME files-help COMMAND hn-files --help)
add_test(NAME files-version COMMAND hn-files --version)
add_test(NAME files-reject-argument COMMAND hn-files one two)
set_tests_properties(files-help files-version files-reject-argument PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
set_tests_properties(files-reject-argument PROPERTIES WILL_FAIL TRUE)


# Shadow the installed module with an invalid provider to exercise startup failure.
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/invalid-import/Holonight/Controls/qmldir"
  "module Holonight.Controls\nHnApplicationWindow 1.0 Missing.qml\n")
add_test(NAME files-qml-failure COMMAND ${CMAKE_COMMAND} -E env
  "QT_QPA_PLATFORM=offscreen"
  "QML_IMPORT_PATH=${CMAKE_CURRENT_BINARY_DIR}/invalid-import:${FILES_RUNTIME_QML_PATH}"
  $<TARGET_FILE:hn-files>)
set_tests_properties(files-qml-failure PROPERTIES WILL_FAIL TRUE TIMEOUT 5)

set_target_properties(files-smoke PROPERTIES QT_QML_MODULE_NO_IMPORT_SCAN TRUE)
set_tests_properties(files-smoke PROPERTIES TIMEOUT 180)

add_test(NAME files-fusion-editing COMMAND files-smoke --gtest_filter=Files.RuntimeStyleEditingShowsValidationAndCommits)
set_tests_properties(files-fusion-editing PROPERTIES ENVIRONMENT
  "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QML_IMPORT_PATH=${FILES_RUNTIME_QML_PATH};FILES_TEST_STYLE=Fusion" TIMEOUT 15)

# Opt in on hosts with a real GPU; each test asserts the backend rather than accepting fallback.
option(FILES_ACCELERATED_SEPARATOR_TESTS "Run GPU separator acceptance (requires OpenGL)" OFF)
foreach(ratio IN ITEMS 1.0 1.25 1.5 1.5625 1.75 2.0)
  add_test(NAME files-separator-software-${ratio}
    COMMAND files-smoke --gtest_filter=Files.WindowSeparatorJunctions)
  set_tests_properties(files-separator-software-${ratio} PROPERTIES ENVIRONMENT
    "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_SCALE_FACTOR=${ratio};QML_IMPORT_PATH=${FILES_RUNTIME_QML_PATH}")
  if(FILES_ACCELERATED_SEPARATOR_TESTS)
    add_test(NAME files-separator-opengl-${ratio}
      COMMAND files-smoke --gtest_filter=Files.WindowSeparatorJunctions)
    set_tests_properties(files-separator-opengl-${ratio} PROPERTIES LABELS accelerated ENVIRONMENT
      "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=rhi;QSG_RHI_BACKEND=opengl;QT_SCALE_FACTOR=${ratio};FILES_SEPARATOR_BACKEND=opengl;QML_IMPORT_PATH=${FILES_RUNTIME_QML_PATH}")
  endif()
endforeach()

# Runner correctness is deterministic; the performance matrix remains opt-in.
add_test(NAME files-development-launcher COMMAND ${Python3_EXECUTABLE}
  "${CMAKE_SOURCE_DIR}/scripts/check-development-launcher.py" "${CMAKE_BINARY_DIR}/run-files")
add_test(NAME files-preview-runner COMMAND ${Python3_EXECUTABLE}
  "${CMAKE_SOURCE_DIR}/scripts/check-measure-preview.py")
set_tests_properties(files-preview-runner PROPERTIES TIMEOUT 30)

# Passive native acceptance: shares main/QML, never installed and never drives input.
add_files_application(files-native-preview-lab ../apps/files/main.cpp native_preview_observer.cpp isolated_preview_acceptance.cpp)
target_link_libraries(files-native-preview-lab PRIVATE Qt6::Test)
target_include_directories(files-native-preview-lab PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(files-native-preview-lab PRIVATE FILES_NATIVE_PREVIEW_LAB)
set_target_properties(files-native-preview-lab PROPERTIES QT_QML_MODULE_NO_IMPORT_SCAN TRUE)
add_test(NAME files-native-preview-runner COMMAND ${Python3_EXECUTABLE}
  "${CMAKE_SOURCE_DIR}/scripts/check-native-preview.py")
set_tests_properties(files-native-preview-runner PROPERTIES TIMEOUT 30)
option(FILES_HOST_RUNTIME_TESTS "Register required host-only runtime acceptance" OFF)
if(FILES_HOST_RUNTIME_TESTS)
  add_test(NAME files-native-preview-observer COMMAND ${Python3_EXECUTABLE}
    "${CMAKE_SOURCE_DIR}/scripts/check-native-observer.py" $<TARGET_FILE:files-native-preview-lab> "${FILES_TEST_IMAGE_RUNTIME}")
  set_tests_properties(files-native-preview-observer PROPERTIES TIMEOUT 15 ENVIRONMENT
    "QML_IMPORT_PATH=${FILES_RUNTIME_QML_PATH}")
  set_tests_properties(files-native-preview-observer PROPERTIES LABELS host-runtime)
endif()

# Synthetic codec visible only to this isolated process; never installed or put on QT_PLUGIN_PATH.
add_library(files-unknown-size-handler MODULE unknown_dimensions/handler.cpp)
target_link_libraries(files-unknown-size-handler PRIVATE Qt6::Gui)
set_target_properties(files-unknown-size-handler PROPERTIES
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/unknown-size-plugins/imageformats")
add_files_application(files-unknown-dimensions unknown_dimensions_test.cpp)
target_link_libraries(files-unknown-dimensions PRIVATE files-private Qt6::Test GTest::gtest)
target_compile_definitions(files-unknown-dimensions PRIVATE
  FILES_UNKNOWN_PLUGIN_PATH="${CMAKE_CURRENT_BINARY_DIR}/unknown-size-plugins")
add_dependencies(files-unknown-dimensions files-unknown-size-handler)
set_target_properties(files-unknown-dimensions PROPERTIES QT_QML_MODULE_NO_IMPORT_SCAN TRUE)
add_test(NAME files-unknown-dimensions COMMAND ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}/scripts/test-lane.py" --framework gtest --inventory "${CMAKE_CURRENT_SOURCE_DIR}/unknown-dimensions-lanes.json" --lane portable -- $<TARGET_FILE:files-unknown-dimensions>)
set_tests_properties(files-unknown-dimensions PROPERTIES TIMEOUT 15)

add_test(NAME files-performance-comparison COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/scripts/check-compare-performance.py")

add_test(NAME consumer-test-lane COMMAND ${Python3_EXECUTABLE}
  "${PROJECT_SOURCE_DIR}/scripts/check-test-lane.py")
add_test(NAME files-test-runtime-preparation COMMAND ${Python3_EXECUTABLE}
  "${PROJECT_SOURCE_DIR}/scripts/check-test-runtime.py")

# Instrumented builds run several times slower; scale every explicit limit.
set(FILES_TEST_TIMEOUT_SCALE 1 CACHE STRING "Multiplier applied to every test TIMEOUT")
if(NOT "${FILES_TEST_TIMEOUT_SCALE}" MATCHES "^[1-9][0-9]*$")
  message(FATAL_ERROR "FILES_TEST_TIMEOUT_SCALE must be a positive integer")
endif()
if(FILES_TSAN_TESTS)
  add_executable(files-tsan-controls tsan_controls.cpp)
  target_link_libraries(files-tsan-controls PRIVATE Qt6::Core)
  foreach(_control IN ITEMS queued lifecycle pool)
    add_test(NAME files-tsan-control-${_control} COMMAND files-tsan-controls ${_control})
    set_tests_properties(files-tsan-control-${_control} PROPERTIES TIMEOUT 20)
  endforeach()

  # Report each worker independently even if TSan terminates a process on its first finding.
  foreach(_case IN ITEMS
      TaskManager.CancelWhileBlockedOnPromptRespondsWithinAPollInterval
      PreviewService.ClosingBlockedTextThenReopeningRejectsOldRequest
      DirectoryModel.DestructionCancelsWorkerWaitingForBatchDelivery
      PathFinderModel.ShutdownIsAsynchronousAndDiscardsLateScanResults)
    add_test(NAME files-tsan-${_case} COMMAND ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}/scripts/test-lane.py"
      --framework gtest --inventory "${CMAKE_CURRENT_SOURCE_DIR}/lanes.json" --lane portable
      --portable-case "${_case}" -- $<TARGET_FILE:files-smoke>)
    set_tests_properties(files-tsan-${_case} PROPERTIES TIMEOUT 180 ENVIRONMENT
      "QML_IMPORT_PATH=${FILES_RUNTIME_QML_PATH};FILES_TEST_TIMEOUT_SCALE=${FILES_TEST_TIMEOUT_SCALE}")
  endforeach()
endif()
set_property(TEST files-smoke files-unknown-dimensions files-smoke-config-isolation
  APPEND PROPERTY ENVIRONMENT "FILES_TEST_TIMEOUT_SCALE=${FILES_TEST_TIMEOUT_SCALE}")
if(NOT FILES_TEST_TIMEOUT_SCALE EQUAL 1)
  get_property(_files_tests DIRECTORY PROPERTY TESTS)
  foreach(_test IN LISTS _files_tests)
    get_test_property(${_test} TIMEOUT _timeout)
    if(_timeout)
      math(EXPR _timeout "${_timeout} * ${FILES_TEST_TIMEOUT_SCALE}")
      set_tests_properties(${_test} PROPERTIES TIMEOUT ${_timeout})
    endif()
  endforeach()
endif()
