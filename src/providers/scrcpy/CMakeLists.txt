find_package(X11 REQUIRED COMPONENTS Xtst xcb)

add_library(qaketerm-scrcpy-provider MODULE
    ScrcpyProvider.cpp
    ScrcpySession.cpp
    ScrcpySession.h
    ScrcpyDevices.h
)
target_link_libraries(qaketerm-scrcpy-provider PRIVATE
    Qt6::Widgets X11::X11 X11::Xtst X11::xcb)
set_target_properties(qaketerm-scrcpy-provider PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/session-providers")

# A normal core install must not silently install the optional module.
install(TARGETS qaketerm-scrcpy-provider
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}/qaketerm/providers"
    COMPONENT scrcpy-provider EXCLUDE_FROM_ALL)

if(BUILD_TESTING)
    add_executable(qaketerm-scrcpy-devices-test tst_scrcpy_devices.cpp)
    target_link_libraries(qaketerm-scrcpy-devices-test PRIVATE Qt6::Core)
    set_target_properties(qaketerm-scrcpy-devices-test PROPERTIES
        AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME qaketerm-scrcpy-devices COMMAND qaketerm-scrcpy-devices-test)
endif()
