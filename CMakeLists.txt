cmake_minimum_required(VERSION 3.21)
project(AIDA VERSION 0.1.0 LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Network Concurrent)
qt_standard_project_setup()

set(AIDA_SOURCES
    src/annotation.h
    src/api_dialog.cpp
    src/api_dialog.h
    src/api_editor.cpp
    src/api_editor.h
    src/canvas.cpp
    src/canvas.h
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
    src/window.cpp
    src/window.h
    src/window_actions.cpp
    src/window_save.cpp
    src/window_task.cpp
    src/window_folder.cpp
)
qt_add_executable(AIDA WIN32 src/main.cpp ${AIDA_SOURCES})
target_compile_features(AIDA PRIVATE cxx_std_17)
target_link_libraries(AIDA PRIVATE Qt6::Widgets Qt6::Network Qt6::Concurrent)
qt_add_resources(AIDA app_icon
    PREFIX "/aida"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/assets"
    FILES assets/aida-caption.png assets/aida-wordmark.png
)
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
        tests/config_check.cpp tests/mock_vision.cpp tests/window_driver.cpp ${AIDA_SOURCES})
    target_compile_features(aida_folder_check PRIVATE cxx_std_17)
    target_link_libraries(aida_folder_check PRIVATE Qt6::Widgets Qt6::Network Qt6::Concurrent Qt6::Test)
    if(WIN32)
        target_link_libraries(aida_folder_check PRIVATE Crypt32)
    endif()
    if(MSVC)
        target_compile_options(aida_folder_check PRIVATE /utf-8)
    endif()
    add_test(NAME aida_folder_check COMMAND aida_folder_check -o aida-folder-results.txt,txt)
    set_tests_properties(aida_folder_check PROPERTIES TIMEOUT 30)
endif()

