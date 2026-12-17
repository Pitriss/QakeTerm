cmake_minimum_required(VERSION 3.21)
project(qaketerm_vmrc_host VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets)
find_package(PkgConfig REQUIRED)
pkg_check_modules(XCB REQUIRED IMPORTED_TARGET xcb)

add_executable(qaketerm-vmrc-host src/main.cpp)
target_link_libraries(qaketerm-vmrc-host PRIVATE Qt6::Widgets PkgConfig::XCB)
target_compile_options(qaketerm-vmrc-host PRIVATE -Wall -Wextra -Wpedantic)
