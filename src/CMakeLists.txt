find_package(X11 QUIET)

add_executable(qaketerm
    main.cpp
    app/MainWindow.cpp
    app/MainWindow.h
    app/MultilinePasteConfirmationFilter.cpp
    app/MultilinePasteConfirmationFilter.h
    app/TerminalPage.cpp
    app/TerminalPage.h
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
    config/TerminalProfile.cpp
    config/TerminalProfile.h
    config/TabTitleSettings.cpp
    config/TabTitleSettings.h
    config/ProfileStore.cpp
    config/ProfileStore.h
    config/ShortcutSettings.cpp
    config/ShortcutSettings.h
    config/QuakeModeSettings.cpp
    config/QuakeModeSettings.h
    platform/GlobalShortcutManager.cpp
    platform/GlobalShortcutManager.h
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

target_compile_definitions(qaketerm
    PRIVATE
        QAKETERM_VERSION="${PROJECT_VERSION}"
)

install(
    TARGETS qaketerm
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
