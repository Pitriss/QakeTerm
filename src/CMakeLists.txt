find_package(X11 QUIET)

add_executable(qaketerm
    main.cpp
    app/MainWindow.cpp
    app/MainWindow.h
    app/MainWindowSession.cpp
    app/MainWindowProviders.cpp
    session/SessionProvider.h
    session/SessionProfileProvider.h
    session/SavedConnections.h
    session/SavedConnections.cpp
    session/SessionManagerPage.h
    session/SessionManagerPage.cpp
    session/SessionUriProvider.h
    session/SessionUri.h
    session/SessionUriRouter.h
    session/SessionInstance.h
    session/SessionTerminalLaunch.h
    session/SessionInstanceLock.h
    session/SessionProviderRegistry.cpp
    session/SessionProviderRegistry.h
    session/SessionPage.cpp
    session/SessionPage.h
    app/MainWindowTray.cpp
    app/MainWindowAutostart.cpp
    app/MultilinePasteConfirmationFilter.cpp
    app/MultilinePasteConfirmationFilter.h
    app/TerminalPage.cpp
    app/TerminalPage.h
    app/TerminalResourceOverlay.cpp
    app/TerminalResourceOverlay.h
    terminal/ProcessTreeSampler.cpp
    terminal/ProcessTreeSampler.h
    app/ColorSchemePreview.cpp
    app/ColorSchemePreview.h
    app/TerminalTabWidget.cpp
    app/TerminalTabWidget.h
    app/TerminalButtonPanel.cpp
    app/TerminalButtonPanel.h
    app/ProfileDialog.cpp
    app/ProfileDialog.h
    app/ShortcutSettingsDialog.cpp
    app/ShortcutSettingsDialog.h
    app/SettingsPage.cpp
    app/SettingsPage.h
    app/TabTitleSettingsWidget.cpp
    app/TabTitleSettingsWidget.h
    config/ColorSchemeCatalog.cpp
    config/ColorSchemeCatalog.h
    config/AutostartManager.cpp
    config/AutostartManager.h
    config/TerminalProfile.cpp
    config/TerminalProfile.h
    config/TabTitleSettings.cpp
    config/TabTitleSettings.h
    config/ProfileStore.cpp
    config/ProfileStore.h
    config/SessionStore.cpp
    config/SessionStore.h
    config/ShortcutSettings.cpp
    config/ShortcutSettings.h
    config/QuakeModeSettings.cpp
    config/QuakeModeSettings.h
    platform/GlobalShortcutManager.cpp
    platform/GlobalShortcutManager.h
    platform/QuakeWorkArea.cpp
    platform/QuakeWorkArea.h
    platform/QuakeX11Animation.cpp
    platform/QuakeX11Animation.h
    terminal/TerminalWidgetFactory.cpp
    terminal/TerminalWidgetFactory.h
    terminal/ShellIntegration.cpp
    terminal/ShellIntegration.h
)

target_include_directories(qaketerm
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(qaketerm
    PRIVATE
        Qt6::Widgets
        Qt6::DBus
        qtermwidget6
)

if(X11_FOUND)
    target_link_libraries(qaketerm PRIVATE X11::X11)
    target_compile_definitions(qaketerm PRIVATE QAKETERM_HAVE_X11=1)
endif()

if(X11_FOUND AND TARGET X11::xcb)
    target_sources(qaketerm PRIVATE platform/X11WorkArea.cpp platform/X11WorkArea.h)
    target_link_libraries(qaketerm PRIVATE X11::xcb)
    target_compile_definitions(qaketerm PRIVATE QAKETERM_HAVE_XCB_WORKAREA=1)
    message(STATUS "QakeTerm: per-monitor X11 work area enabled")
else()
    message(STATUS "QakeTerm: XCB work-area support unavailable; using Qt geometry")
endif()

target_compile_definitions(qaketerm
    PRIVATE
        QAKETERM_VERSION="${PROJECT_VERSION}"
        QAKETERM_SESSION_PROVIDER_DIR="${CMAKE_INSTALL_FULL_LIBDIR}/qaketerm/providers"
)

install(
    TARGETS qaketerm
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

# Keep the ordinary terminal-only build free of provider dependencies.
option(QAKETERM_BUILD_SCRCPY_PROVIDER "Build the optional Android scrcpy provider" OFF)
if(QAKETERM_BUILD_SCRCPY_PROVIDER)
    add_subdirectory(providers/scrcpy)
endif()

option(QAKETERM_BUILD_VMRC_PROVIDER "Build the optional VMware Remote Console provider" OFF)
if(QAKETERM_BUILD_VMRC_PROVIDER)
    add_subdirectory(providers/vmrc)
endif()

if(BUILD_TESTING)
    add_executable(qaketerm-saved-connections-test session/tst_saved_connections.cpp
        session/SavedConnections.cpp)
    target_link_libraries(qaketerm-saved-connections-test PRIVATE Qt6::Core)
    set_target_properties(qaketerm-saved-connections-test PROPERTIES
        AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME qaketerm-saved-connections COMMAND qaketerm-saved-connections-test)
endif()

if(BUILD_TESTING)
    add_executable(qaketerm-session-instance-lock-test session/tst_session_instance_lock.cpp
        session/SessionInstanceLock.h)
    set_target_properties(qaketerm-session-instance-lock-test PROPERTIES
        AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME qaketerm-session-instance-lock COMMAND qaketerm-session-instance-lock-test)
    set_tests_properties(qaketerm-session-instance-lock PROPERTIES TIMEOUT 10)
endif()

if(BUILD_TESTING)
    add_executable(qaketerm-session-router-test session/tst_session_router.cpp
        session/SessionUriRouter.h session/SessionInstance.h)
    # moc must use an include-path-relative header, not a path relative to
    # the generated file: the build directory may be reached via a symlink.
    target_include_directories(qaketerm-session-router-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    set_target_properties(qaketerm-session-router-test PROPERTIES AUTOMOC_PATH_PREFIX ON)
    target_link_libraries(qaketerm-session-router-test PRIVATE Qt6::Core Qt6::DBus)
    # Use an isolated bus, never the developer's running QakeTerm router.
    find_program(QAKETERM_DBUS_RUN_SESSION dbus-run-session)
    if(QAKETERM_DBUS_RUN_SESSION)
        add_test(NAME qaketerm-session-router COMMAND "${QAKETERM_DBUS_RUN_SESSION}"
            -- $<TARGET_FILE:qaketerm-session-router-test>)
        set_tests_properties(qaketerm-session-router PROPERTIES TIMEOUT 25)
    endif()
endif()

option(QAKETERM_BUILD_RDP_PROVIDER "Build the optional FreeRDP X11 provider" OFF)
if(QAKETERM_BUILD_RDP_PROVIDER)
    add_subdirectory(providers/rdp)
endif()

option(QAKETERM_BUILD_VNC_PROVIDER "Build the optional native LibVNCClient provider" OFF)
if(QAKETERM_BUILD_VNC_PROVIDER)
    add_subdirectory(providers/vnc)
endif()

option(QAKETERM_BUILD_SSH_PROVIDER "Build the optional native SSH provider and qts-cli" OFF)
if(QAKETERM_BUILD_SSH_PROVIDER)
    add_subdirectory(providers/ssh)
endif()
