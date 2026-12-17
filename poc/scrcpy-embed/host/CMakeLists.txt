cmake_minimum_required(VERSION 3.21)
project(qaketerm_scrcpy_host VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets)
find_package(X11 REQUIRED COMPONENTS Xtst)

add_executable(qaketerm-scrcpy-host
    src/main.cpp
    src/ScrcpyHostWindow.cpp
    src/ScrcpyHostWindow.h
)

target_link_libraries(qaketerm-scrcpy-host PRIVATE Qt6::Widgets X11::X11 X11::Xtst)
target_compile_options(qaketerm-scrcpy-host PRIVATE -Wall -Wextra -Wpedantic)
