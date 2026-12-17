find_package(PkgConfig REQUIRED)
pkg_check_modules(XCB REQUIRED IMPORTED_TARGET xcb)

add_library(qaketerm-vmrc-provider MODULE VmrcProvider.cpp VmrcTitle.h)
target_link_libraries(qaketerm-vmrc-provider PRIVATE Qt6::Widgets PkgConfig::XCB)
set_target_properties(qaketerm-vmrc-provider PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/session-providers")

install(TARGETS qaketerm-vmrc-provider
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}/qaketerm/providers"
    COMPONENT vmrc-provider EXCLUDE_FROM_ALL)

# Register the scheme association as a choice, not as the user's default.
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/../../../data/io.github.pitriss.qaketerm.vmrc.desktop"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/applications"
    COMPONENT vmrc-provider EXCLUDE_FROM_ALL)

if(BUILD_TESTING)
    add_executable(qaketerm-vmrc-uri-test tst_vmrc_uri.cpp)
    target_link_libraries(qaketerm-vmrc-uri-test PRIVATE Qt6::Core)
    set_target_properties(qaketerm-vmrc-uri-test PROPERTIES
        AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME qaketerm-vmrc-uri COMMAND qaketerm-vmrc-uri-test)
    add_executable(qaketerm-vmrc-title-test tst_vmrc_title.cpp)
    target_link_libraries(qaketerm-vmrc-title-test PRIVATE Qt6::Core)
    set_target_properties(qaketerm-vmrc-title-test PROPERTIES
        AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME qaketerm-vmrc-title COMMAND qaketerm-vmrc-title-test)
endif()
