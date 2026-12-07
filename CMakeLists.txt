cmake_minimum_required(VERSION 3.21)
project(AIDA VERSION 0.1.0 LANGUAGES CXX)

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

set(AIDA_SOURCES
    src/annotation.h
    src/api_dialog.cpp
    src/api_dialog.h
    src/api_editor.cpp
    src/api_editor.h
    src/canvas.cpp
    src/canvas.h
    src/canvas_input.cpp
    src/combo.cpp
    src/combo.h
    src/crops.cpp
    src/crops.h
    src/dataset.cpp
    src/dataset_files.cpp
    src/dataset_files.h
    src/dataset.h
    src/dataset_output.cpp
    src/dataset_resume.cpp
    src/dataset_rows.h
    src/folder.cpp
    src/folder.h
    src/glass.cpp
    src/glass.h
    src/language.cpp
    src/language.h
    src/palette.cpp
    src/palette.h
    src/protocol.cpp
    src/protocol.h
    src/session.cpp
    src/session.h
    src/ui.cpp
    src/ui.h
    src/vision.cpp
    src/vision.h
    src/vision_client_profiles.cpp
    src/vision_legacy.cpp
    src/vision_legacy.h
    src/vision_profiles.cpp
    src/vision_profiles.h
    src/welcome.cpp
    src/welcome.h
    src/window.cpp
    src/window.h
    src/window_actions.cpp
    src/window_save.cpp
    src/window_task.cpp
    src/window_folder.cpp
    src/window_interface.cpp
)
add_library(aida_resources OBJECT)
target_link_libraries(aida_resources PRIVATE Qt6::Core)
qt_add_lrelease(aida_resources TS_FILES translations/aida_zh_CN.ts QM_FILES_OUTPUT_VARIABLE aida_messages)
set_source_files_properties("${aida_messages}" PROPERTIES QT_RESOURCE_ALIAS aida_zh_CN.qm)
qt_add_resources(aida_resources aida_messages PREFIX "/i18n" FILES "${aida_messages}" "${aida_qt_zh}")
qt_add_resources(aida_resources app_icon
    PREFIX "/aida"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/assets"
    FILES assets/aida-caption.png assets/aida-wordmark.png)

qt_add_executable(AIDA WIN32 src/main.cpp ${AIDA_SOURCES})
target_compile_features(AIDA PRIVATE cxx_std_17)
target_link_libraries(AIDA PRIVATE aida_resources Qt6::Widgets Qt6::Network Qt6::Concurrent)
if(WIN32)
    enable_language(RC)
    configure_file(assets/aida.rc.in aida.rc @ONLY)
    target_sources(AIDA PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/aida.rc")
    target_link_libraries(AIDA PRIVATE Crypt32)
endif()
if(MSVC)
    target_compile_options(AIDA PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/utf-8;/W4>")
endif()

option(AIDA_BUILD_TESTS "Build AIDA regression tests" OFF)
if(AIDA_BUILD_TESTS)
    enable_testing()
    find_package(Qt6 6.5 REQUIRED COMPONENTS Test)
    qt_add_executable(aida_folder_check
        tests/folder_check.cpp tests/folder_check.h tests/resume_check.cpp
        tests/config_check.cpp tests/language_check.cpp tests/mock_vision.cpp tests/window_driver.cpp ${AIDA_SOURCES})
    target_compile_features(aida_folder_check PRIVATE cxx_std_17)
    target_link_libraries(aida_folder_check PRIVATE aida_resources Qt6::Widgets Qt6::Network Qt6::Concurrent Qt6::Test)
    if(WIN32)
        target_link_libraries(aida_folder_check PRIVATE Crypt32)
    endif()
    if(MSVC)
        target_compile_options(aida_folder_check PRIVATE /utf-8)
    endif()
    add_test(NAME aida_folder_check COMMAND aida_folder_check -o aida-folder-results.txt,txt)
    set_tests_properties(aida_folder_check PROPERTIES TIMEOUT 30)
endif()

