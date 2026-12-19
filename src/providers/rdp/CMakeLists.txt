find_package(X11 REQUIRED COMPONENTS xcb)

add_library(qaketerm-rdp-provider MODULE
    RdpProvider.cpp
    RdpOptions.h
    RdpCredentials.h
    RdpProfileFields.h
    RdpX11Host.h
)
target_include_directories(qaketerm-rdp-provider PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qaketerm-rdp-provider PRIVATE Qt6::Widgets Qt6::DBus X11::xcb)
set_target_properties(qaketerm-rdp-provider PROPERTIES
    AUTOMOC_PATH_PREFIX ON
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/session-providers")

install(TARGETS qaketerm-rdp-provider
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}/qaketerm/providers"
    COMPONENT rdp-provider EXCLUDE_FROM_ALL)

if(BUILD_TESTING)
    add_executable(qaketerm-rdp-options-test tst_rdp_options.cpp)
    target_link_libraries(qaketerm-rdp-options-test PRIVATE Qt6::Core)
    set_target_properties(qaketerm-rdp-options-test PROPERTIES
        AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME qaketerm-rdp-options COMMAND qaketerm-rdp-options-test)

    add_executable(qaketerm-rdp-field-editor-test tst_rdp_field_editor.cpp)
    target_link_libraries(qaketerm-rdp-field-editor-test PRIVATE Qt6::Widgets)
    set_target_properties(qaketerm-rdp-field-editor-test PROPERTIES
        AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME qaketerm-rdp-field-editor COMMAND qaketerm-rdp-field-editor-test)
    set_tests_properties(qaketerm-rdp-field-editor PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(qaketerm-rdp-credentials-test tst_rdp_credentials.cpp)
    target_link_libraries(qaketerm-rdp-credentials-test PRIVATE Qt6::Widgets Qt6::DBus)
    set_target_properties(qaketerm-rdp-credentials-test PROPERTIES
        AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME qaketerm-rdp-credentials COMMAND qaketerm-rdp-credentials-test)
    set_tests_properties(qaketerm-rdp-credentials PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 20)

    add_executable(qaketerm-rdp-x11-host-test tst_rdp_x11_host.cpp)
    target_link_libraries(qaketerm-rdp-x11-host-test PRIVATE X11::xcb)
    set_target_properties(qaketerm-rdp-x11-host-test PROPERTIES
        AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    find_program(QAKETERM_RDP_XVFB_RUN xvfb-run)
    find_program(QAKETERM_RDP_XAUTH xauth)
    if(QAKETERM_RDP_XVFB_RUN AND QAKETERM_RDP_XAUTH)
        add_test(NAME qaketerm-rdp-x11-host COMMAND "${QAKETERM_RDP_XVFB_RUN}"
            -a $<TARGET_FILE:qaketerm-rdp-x11-host-test>)
        set_tests_properties(qaketerm-rdp-x11-host PROPERTIES TIMEOUT 20)
    endif()
endif()
