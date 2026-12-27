find_package(X11 REQUIRED COMPONENTS Xtst xcb)
find_package(Qt6 6.6 REQUIRED COMPONENTS Network)
find_package(LibArchive REQUIRED)

file(STRINGS "${PROJECT_SOURCE_DIR}/packaging/scrcpy-runtime.conf" _scrcpy_runtime_lines
    REGEX "^(SCRCPY_VERSION|SCRCPY_RUNTIME_REVISION|SCRCPY_OFFICIAL_LINUX_AMD64_SHA256)=")
foreach(_line IN LISTS _scrcpy_runtime_lines)
    if(_line MATCHES "^([^=]+)=(.*)$")
        set(${CMAKE_MATCH_1} "${CMAKE_MATCH_2}")
    endif()
endforeach()
foreach(_required SCRCPY_VERSION SCRCPY_RUNTIME_REVISION SCRCPY_OFFICIAL_LINUX_AMD64_SHA256)
    if(NOT DEFINED ${_required})
        message(FATAL_ERROR "Missing ${_required} in packaging/scrcpy-runtime.conf")
    endif()
endforeach()

add_library(qaketerm-scrcpy-provider MODULE
    ScrcpyProvider.cpp
    ScrcpySession.cpp
    ScrcpySession.h
    ScrcpyAppPanel.cpp
    ScrcpyAppPanel.h
    ScrcpyApps.h
    ScrcpyConnection.h
    ScrcpyDevices.h
    ScrcpyRuntime.cpp
    ScrcpyRuntime.h
)
target_compile_definitions(qaketerm-scrcpy-provider PRIVATE
    QAKETERM_SCRCPY_VERSION="${SCRCPY_VERSION}"
    QAKETERM_SCRCPY_RUNTIME_REVISION="${SCRCPY_RUNTIME_REVISION}"
    QAKETERM_SCRCPY_OFFICIAL_AMD64_SHA256="${SCRCPY_OFFICIAL_LINUX_AMD64_SHA256}")
target_link_libraries(qaketerm-scrcpy-provider PRIVATE
    Qt6::Widgets Qt6::Network LibArchive::LibArchive X11::X11 X11::Xtst X11::xcb)
set_target_properties(qaketerm-scrcpy-provider PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/session-providers")

# A normal core install must not silently install the optional module.
install(TARGETS qaketerm-scrcpy-provider
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}/qaketerm/providers"
    COMPONENT scrcpy-provider)

if(BUILD_TESTING)
    add_executable(qaketerm-scrcpy-devices-test tst_scrcpy_devices.cpp)
    target_link_libraries(qaketerm-scrcpy-devices-test PRIVATE Qt6::Core)
    set_target_properties(qaketerm-scrcpy-devices-test PROPERTIES
        AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME qaketerm-scrcpy-devices COMMAND qaketerm-scrcpy-devices-test)

    add_executable(qaketerm-scrcpy-apps-test tst_scrcpy_apps.cpp)
    target_link_libraries(qaketerm-scrcpy-apps-test PRIVATE Qt6::Core)
    set_target_properties(qaketerm-scrcpy-apps-test PROPERTIES
        AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME qaketerm-scrcpy-apps COMMAND qaketerm-scrcpy-apps-test)
endif()
