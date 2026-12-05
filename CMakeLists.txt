cmake_minimum_required(VERSION 3.21)
project(AIDA VERSION 0.1.0 LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Network)
qt_standard_project_setup()

qt_add_executable(AIDA WIN32
    src/main.cpp
    src/annotation.h
    src/canvas.cpp
    src/canvas.h
    src/dataset.cpp
    src/dataset.h
    src/vision.cpp
    src/vision.h
    src/window.cpp
    src/window.h
)
target_compile_features(AIDA PRIVATE cxx_std_17)
target_link_libraries(AIDA PRIVATE Qt6::Widgets Qt6::Network)
if(MSVC)
    target_compile_options(AIDA PRIVATE /utf-8 /W4)
endif()

