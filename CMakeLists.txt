cmake_minimum_required(VERSION 3.21)
project(AIDA VERSION 0.2.0 LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Network Concurrent LinguistTools)
qt_standard_project_setup()

get_target_property(aida_qmake Qt6::qmake IMPORTED_LOCATION)
execute_process(COMMAND "${aida_qmake}" -query QT_INSTALL_TRANSLATIONS
    OUTPUT_VARIABLE aida_qt_translations OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
set(aida_qt_zh "${aida_qt_translations}/qtbase_zh_CN.qm")
if(NOT EXISTS "${aida_qt_zh}")
    message(FATAL_ERROR "Install the Qt translations package for the selected Qt kit (qtbase_zh_CN.qm).")
endif()
set_source_files_properties("${aida_qt_zh}" PROPERTIES QT_RESOURCE_ALIAS qtbase_zh_CN.qm)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/utf-8;/W4;/MP4>")
endif()

# The application and its regression tests use the same compiled implementations.
add_library(aida_core STATIC
    src/review_task.cpp src/review_task.h
    src/annotation.h src/session.cpp src/session.h src/folder.cpp src/folder.h
    src/contour.cpp src/contour.h src/language.cpp src/language.h
    src/dataset.cpp src/dataset.h src/dataset_files.cpp src/dataset_files.h
    src/dataset_write.cpp src/dataset_write.h
    src/dataset_output.cpp src/dataset_resume.cpp src/dataset_contour.cpp
    src/dataset_rows.h src/segmentation_rows.cpp)
target_link_libraries(aida_core PUBLIC Qt6::Gui)

add_library(aida_inference STATIC
    src/inference.cpp src/inference.h src/background_job.h
    src/segmentation.cpp src/segmentation.h src/crops.cpp src/crops.h
    src/protocol.cpp src/protocol.h src/vision.cpp src/vision.h
    src/vision_client_profiles.cpp src/vision_profiles.cpp src/vision_profiles.h
    src/vision_legacy.cpp src/vision_legacy.h)
target_link_libraries(aida_inference PUBLIC aida_core Qt6::Network Qt6::Concurrent)
if(WIN32)
    target_link_libraries(aida_inference PRIVATE Crypt32)
endif()

add_library(aida_widgets STATIC
    src/api_dialog.cpp src/api_dialog.h src/api_editor.cpp src/api_editor.h
    src/canvas.cpp src/canvas.h src/canvas_input.cpp src/canvas_contour.cpp
    src/combo.cpp src/combo.h src/glass.cpp src/glass.h src/palette.cpp src/palette.h
    src/ui.cpp src/ui.h src/welcome.cpp src/welcome.h
    src/window.cpp src/window.h src/window_actions.cpp src/window_contour.cpp
    src/window_save.cpp src/window_task.cpp src/window_folder.cpp src/window_interface.cpp)
target_link_libraries(aida_widgets PUBLIC aida_inference Qt6::Widgets)

set(AIDA_ONNXRUNTIME_ROOT "" CACHE PATH "ONNX Runtime C/C++ SDK directory")
if(AIDA_ONNXRUNTIME_ROOT)
    string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" ort_processor)
    if(CMAKE_SIZEOF_VOID_P EQUAL 4)
        set(ort_rid win-x86)
    elseif(ort_processor MATCHES "aarch64|arm64" OR CMAKE_GENERATOR_PLATFORM STREQUAL "ARM64")
        set(ort_rid win-arm64)
    else()
        set(ort_rid win-x64)
    endif()
    find_path(ort_include onnxruntime_cxx_api.h
        PATHS "${AIDA_ONNXRUNTIME_ROOT}" PATH_SUFFIXES include build/native/include NO_DEFAULT_PATH REQUIRED)
    find_library(ort_library onnxruntime
        PATHS "${AIDA_ONNXRUNTIME_ROOT}" PATH_SUFFIXES lib runtimes/${ort_rid}/native NO_DEFAULT_PATH REQUIRED)
    if(WIN32)
        find_file(ort_dll onnxruntime.dll PATHS "${AIDA_ONNXRUNTIME_ROOT}"
            PATH_SUFFIXES lib bin runtimes/${ort_rid}/native NO_DEFAULT_PATH REQUIRED)
    endif()
    target_include_directories(aida_inference SYSTEM PRIVATE "${ort_include}")
    target_link_libraries(aida_inference PRIVATE "${ort_library}")
    target_compile_definitions(aida_inference PRIVATE AIDA_ONNXRUNTIME)
endif()

function(aida_deploy_runtime target)
    if(WIN32 AND AIDA_ONNXRUNTIME_ROOT)
        add_custom_command(TARGET ${target} POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${ort_dll}" "$<TARGET_FILE_DIR:${target}>" VERBATIM)
    endif()
endfunction()

add_library(aida_resources OBJECT)
target_link_libraries(aida_resources PRIVATE Qt6::Core)
qt_add_lrelease(aida_resources TS_FILES translations/aida_zh_CN.ts QM_FILES_OUTPUT_VARIABLE aida_messages)
set_source_files_properties("${aida_messages}" PROPERTIES QT_RESOURCE_ALIAS aida_zh_CN.qm)
qt_add_resources(aida_resources aida_messages PREFIX "/i18n" FILES "${aida_messages}" "${aida_qt_zh}")
qt_add_resources(aida_resources app_icon
    PREFIX "/aida"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/assets"
    FILES assets/aida-caption.png assets/aida-wordmark.png)

qt_add_executable(AIDA WIN32 src/main.cpp)
target_link_libraries(AIDA PRIVATE aida_resources aida_widgets)
aida_deploy_runtime(AIDA)
if(WIN32)
    enable_language(RC)
    configure_file(assets/aida.rc.in aida.rc @ONLY)
    target_sources(AIDA PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/aida.rc")
endif()

option(AIDA_BUILD_TESTS "Build AIDA regression tests" OFF)
if(AIDA_BUILD_TESTS)
    enable_testing()
    find_package(Qt6 6.5 REQUIRED COMPONENTS Test)
    add_executable(aida_core_check tests/core_check.cpp)
    target_link_libraries(aida_core_check PRIVATE aida_core Qt6::Test)
    add_test(NAME aida_core_check COMMAND aida_core_check -o aida-core-results.txt,txt)

    qt_add_executable(aida_folder_check
        tests/folder_check.cpp tests/folder_check.h tests/resume_check.cpp
        tests/config_check.cpp tests/language_check.cpp tests/mock_vision.cpp tests/window_driver.cpp
        tests/contour_check.cpp tests/workflow_check.cpp)
    target_link_libraries(aida_folder_check PRIVATE aida_resources aida_widgets Qt6::Test)
    aida_deploy_runtime(aida_folder_check)
    add_test(NAME aida_folder_check COMMAND aida_folder_check -o aida-folder-results.txt,txt)
    set_tests_properties(aida_folder_check PROPERTIES TIMEOUT 60)
endif()
