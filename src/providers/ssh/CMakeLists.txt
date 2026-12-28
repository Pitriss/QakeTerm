add_library(qaketerm-ssh-provider MODULE SshProvider.cpp SshOptions.h SshProfileFields.h)
target_include_directories(qaketerm-ssh-provider PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qaketerm-ssh-provider PRIVATE Qt6::Widgets Qt6::DBus)
target_compile_definitions(qaketerm-ssh-provider PRIVATE
    QAKETERM_SSH_CLI_PATH="${CMAKE_INSTALL_FULL_BINDIR}/qts-cli")
set_target_properties(qaketerm-ssh-provider PROPERTIES AUTOMOC_PATH_PREFIX ON
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/session-providers")

add_executable(qts-cli qts_cli.cpp ../../session/SavedConnections.cpp)
target_link_libraries(qts-cli PRIVATE Qt6::Widgets Qt6::DBus)
target_compile_definitions(qts-cli PRIVATE
    QAKETERM_SSH_ASKPASS_PATH="${CMAKE_INSTALL_FULL_LIBEXECDIR}/qaketerm/qaketerm-ssh-askpass")
set_target_properties(qts-cli PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

add_executable(qaketerm-ssh-askpass SshAskpass.cpp)
target_link_libraries(qaketerm-ssh-askpass PRIVATE Qt6::Widgets Qt6::DBus)
set_target_properties(qaketerm-ssh-askpass PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_dependencies(qaketerm-ssh-provider qts-cli qaketerm-ssh-askpass)

install(TARGETS qaketerm-ssh-provider LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}/qaketerm/providers")
install(TARGETS qts-cli RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(TARGETS qaketerm-ssh-askpass RUNTIME DESTINATION "${CMAKE_INSTALL_LIBEXECDIR}/qaketerm")

if(BUILD_TESTING)
    add_executable(qaketerm-ssh-options-test tst_ssh_options.cpp)
    target_link_libraries(qaketerm-ssh-options-test PRIVATE Qt6::Core)
    set_target_properties(qaketerm-ssh-options-test PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME qaketerm-ssh-options COMMAND qaketerm-ssh-options-test)
    find_program(QAKETERM_PTY_SCRIPT script)
    if(QAKETERM_PTY_SCRIPT)
        add_test(NAME qaketerm-ssh-remote-titles COMMAND bash
            "${CMAKE_CURRENT_SOURCE_DIR}/test_remote_titles.sh"
            $<TARGET_FILE:qaketerm-ssh-options-test> "${QAKETERM_PTY_SCRIPT}")
        set_tests_properties(qaketerm-ssh-remote-titles PROPERTIES TIMEOUT 15)
    endif()
    add_test(NAME qaketerm-ssh-cli-help COMMAND qts-cli --help)
    add_test(NAME qaketerm-ssh-cli COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/test_cli.sh" $<TARGET_FILE:qts-cli>)
    set_tests_properties(qaketerm-ssh-cli PROPERTIES TIMEOUT 20)
    add_executable(qaketerm-ssh-picker-test tst_ssh_picker.cpp)
    target_link_libraries(qaketerm-ssh-picker-test PRIVATE Qt6::Widgets)
    set_target_properties(qaketerm-ssh-picker-test PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME qaketerm-ssh-picker COMMAND qaketerm-ssh-picker-test)
    set_tests_properties(qaketerm-ssh-picker PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 15)
    add_executable(qaketerm-ssh-import-test tst_ssh_import.cpp)
    target_link_libraries(qaketerm-ssh-import-test PRIVATE Qt6::Core)
    set_target_properties(qaketerm-ssh-import-test PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME qaketerm-ssh-import COMMAND qaketerm-ssh-import-test)
endif()
