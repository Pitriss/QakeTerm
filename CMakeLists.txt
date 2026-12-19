cmake_minimum_required(VERSION 3.25)

project(QakeTerm
    VERSION 0.4.0
    DESCRIPTION "Standalone Qt 6 terminal manager"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOMOC_PATH_PREFIX ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

include(GNUInstallDirs)
include(CTest)

find_package(Qt6 6.6 REQUIRED COMPONENTS Widgets DBus)
find_package(qtermwidget6 CONFIG REQUIRED)

add_subdirectory(src)

if(BUILD_TESTING)
    find_package(Qt6 6.6 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()

install(
    FILES data/io.github.pitriss.qaketerm.desktop
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications
)
