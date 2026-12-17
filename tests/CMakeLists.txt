# Use the imported qtermwidget6 target from the root find_package() for
# every terminal-dependent test, including on the first clean configure.

add_executable(qaketerm-tests
    tst_profiles.cpp
    ../src/config/TerminalProfile.cpp
    ../src/config/TerminalProfile.h
    ../src/config/TabTitleSettings.cpp
    ../src/config/TabTitleSettings.h
    ../src/config/ProfileStore.cpp
    ../src/config/ProfileStore.h
)

target_include_directories(qaketerm-tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/config
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/app
)

target_link_libraries(qaketerm-tests
    PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(NAME qaketerm-profiles COMMAND qaketerm-tests)


add_executable(qaketerm-tab-title-tests
    tst_tab_title_settings.cpp
    ../src/config/TabTitleSettings.cpp
    ../src/config/TabTitleSettings.h
)

target_include_directories(qaketerm-tab-title-tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/config
)

target_link_libraries(qaketerm-tab-title-tests
    PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(NAME qaketerm-tab-title-settings COMMAND qaketerm-tab-title-tests)

add_executable(qaketerm-tab-tests
    tst_terminal_tabs.cpp
    ../src/app/TerminalTabWidget.cpp
    ../src/app/TerminalTabWidget.h
)

target_include_directories(qaketerm-tab-tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/app
)

target_link_libraries(qaketerm-tab-tests
    PRIVATE
        Qt6::Widgets
        Qt6::Test
)

add_test(NAME qaketerm-terminal-tabs COMMAND qaketerm-tab-tests)
set_tests_properties(qaketerm-terminal-tabs PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)


add_executable(qaketerm-color-scheme-tests
    tst_color_schemes.cpp
    ../src/config/ColorSchemeCatalog.cpp
    ../src/config/ColorSchemeCatalog.h
)

target_include_directories(qaketerm-color-scheme-tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/config
)

target_link_libraries(qaketerm-color-scheme-tests
    PRIVATE
        Qt6::Widgets
        Qt6::Test
        qtermwidget6
)

add_test(NAME qaketerm-color-schemes COMMAND qaketerm-color-scheme-tests)
set_tests_properties(qaketerm-color-schemes PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)


add_executable(qaketerm-terminal-page-tests
    tst_terminal_page.cpp
    ../src/app/TerminalPage.cpp
    ../src/app/TerminalPage.h
    ../src/app/TerminalResourceOverlay.cpp
    ../src/app/TerminalResourceOverlay.h
    ../src/terminal/ProcessTreeSampler.cpp
    ../src/terminal/ProcessTreeSampler.h
)

target_include_directories(qaketerm-terminal-page-tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/app
)

target_link_libraries(qaketerm-terminal-page-tests
    PRIVATE
        Qt6::Widgets
        Qt6::Test
        qtermwidget6
)

add_test(NAME qaketerm-terminal-page COMMAND qaketerm-terminal-page-tests)
set_tests_properties(qaketerm-terminal-page PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

add_executable(qaketerm-shell-integration-tests
    tst_shell_integration.cpp
    ../src/terminal/ShellIntegration.cpp
    ../src/terminal/ShellIntegration.h
)

target_include_directories(qaketerm-shell-integration-tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/terminal
)

target_link_libraries(qaketerm-shell-integration-tests
    PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(NAME qaketerm-shell-integration COMMAND qaketerm-shell-integration-tests)

add_executable(qaketerm-button-panel-tests
    tst_terminal_button_panel.cpp
    ../src/app/TerminalButtonPanel.cpp
    ../src/app/TerminalButtonPanel.h
    ../src/app/TerminalTabWidget.cpp
    ../src/app/TerminalTabWidget.h
)

target_include_directories(qaketerm-button-panel-tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/app
)

target_link_libraries(qaketerm-button-panel-tests
    PRIVATE
        Qt6::Widgets
        Qt6::Test
)

add_test(NAME qaketerm-button-panel COMMAND qaketerm-button-panel-tests)
set_tests_properties(qaketerm-button-panel PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

add_executable(qaketerm-terminal-factory-tests
    tst_terminal_factory.cpp
    ../src/terminal/TerminalWidgetFactory.cpp
    ../src/terminal/TerminalWidgetFactory.h
    ../src/terminal/ShellIntegration.cpp
    ../src/terminal/ShellIntegration.h
    ../src/config/TerminalProfile.cpp
    ../src/config/TerminalProfile.h
    ../src/config/TabTitleSettings.cpp
    ../src/config/TabTitleSettings.h
    ../src/config/ColorSchemeCatalog.cpp
    ../src/config/ColorSchemeCatalog.h
)

target_include_directories(qaketerm-terminal-factory-tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/config
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/terminal
)

target_link_libraries(qaketerm-terminal-factory-tests
    PRIVATE
        Qt6::Widgets
        Qt6::Test
        qtermwidget6
)

add_test(NAME qaketerm-terminal-factory COMMAND qaketerm-terminal-factory-tests)
set_tests_properties(qaketerm-terminal-factory PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

add_executable(qaketerm-multiline-paste-tests
    tst_multiline_paste_confirmation.cpp
    ../src/app/MultilinePasteConfirmationFilter.cpp
    ../src/app/MultilinePasteConfirmationFilter.h
)

target_include_directories(qaketerm-multiline-paste-tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/app
)

target_link_libraries(qaketerm-multiline-paste-tests
    PRIVATE
        Qt6::Widgets
        Qt6::Test
        qtermwidget6
)

add_test(NAME qaketerm-multiline-paste COMMAND qaketerm-multiline-paste-tests)
set_tests_properties(qaketerm-multiline-paste PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)


add_executable(qaketerm-shortcut-settings-tests
    tst_shortcut_settings.cpp
    ../src/config/ShortcutSettings.cpp
    ../src/config/ShortcutSettings.h
    ../src/app/ShortcutSettingsDialog.cpp
    ../src/app/ShortcutSettingsDialog.h
)

target_include_directories(qaketerm-shortcut-settings-tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/config
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/app
)

target_link_libraries(qaketerm-shortcut-settings-tests
    PRIVATE
        Qt6::Widgets
        Qt6::Test
)

add_test(NAME qaketerm-shortcut-settings COMMAND qaketerm-shortcut-settings-tests)
set_tests_properties(qaketerm-shortcut-settings PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)


add_executable(qaketerm-settings-page-tests
    tst_settings_page.cpp
    ../src/app/SettingsPage.cpp
    ../src/app/SettingsPage.h
    ../src/app/ProfileDialog.cpp
    ../src/app/ProfileDialog.h
    ../src/app/ShortcutSettingsDialog.cpp
    ../src/app/ShortcutSettingsDialog.h
    ../src/app/TabTitleSettingsWidget.cpp
    ../src/app/TabTitleSettingsWidget.h
    ../src/app/ColorSchemePreview.cpp
    ../src/app/ColorSchemePreview.h
    ../src/config/ColorSchemeCatalog.cpp
    ../src/config/ColorSchemeCatalog.h
    ../src/config/TerminalProfile.cpp
    ../src/config/TerminalProfile.h
    ../src/config/TabTitleSettings.cpp
    ../src/config/TabTitleSettings.h
    ../src/config/ShortcutSettings.cpp
    ../src/config/ShortcutSettings.h
)

target_include_directories(qaketerm-settings-page-tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/app
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/config
)

target_link_libraries(qaketerm-settings-page-tests
    PRIVATE
        Qt6::Widgets
        Qt6::Test
        qtermwidget6
)

add_test(NAME qaketerm-settings-page COMMAND qaketerm-settings-page-tests)
set_tests_properties(qaketerm-settings-page PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)


add_executable(qaketerm-quake-settings-tests
    tst_quake_mode_settings.cpp
    ../src/config/QuakeModeSettings.cpp
    ../src/config/QuakeModeSettings.h
)

target_include_directories(qaketerm-quake-settings-tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/config
)

target_link_libraries(qaketerm-quake-settings-tests
    PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(NAME qaketerm-quake-settings COMMAND qaketerm-quake-settings-tests)

# Keep all widget tests runnable in headless Debian CI containers.
get_property(QAKETERM_CTESTS DIRECTORY PROPERTY TESTS)
set_tests_properties(${QAKETERM_CTESTS} PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

add_executable(qaketerm-x11-work-area-tests tst_x11_work_area.cpp)
set_target_properties(qaketerm-x11-work-area-tests PROPERTIES
    AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_include_directories(qaketerm-x11-work-area-tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/platform)
add_test(NAME qaketerm-x11-work-area COMMAND qaketerm-x11-work-area-tests)

add_executable(qaketerm-session-store-tests
    tst_session_store.cpp
    ../src/config/SessionStore.cpp
    ../src/config/SessionStore.h
)
target_include_directories(qaketerm-session-store-tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/config)
target_link_libraries(qaketerm-session-store-tests PRIVATE Qt6::Core Qt6::Test)
add_test(NAME qaketerm-session-store COMMAND qaketerm-session-store-tests)

add_executable(qaketerm-resource-sampler-tests
    tst_process_tree_sampler.cpp
    ../src/terminal/ProcessTreeSampler.cpp
    ../src/terminal/ProcessTreeSampler.h
)
set_target_properties(qaketerm-resource-sampler-tests PROPERTIES
    AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_include_directories(qaketerm-resource-sampler-tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/terminal)
add_test(NAME qaketerm-resource-sampler COMMAND qaketerm-resource-sampler-tests)
add_executable(qaketerm-autostart-manager-tests
    tst_autostart_manager.cpp
    ../src/config/AutostartManager.cpp
    ../src/config/AutostartManager.h
)

target_include_directories(qaketerm-autostart-manager-tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/config
)

target_link_libraries(qaketerm-autostart-manager-tests
    PRIVATE
        Qt6::Core
        Qt6::Test
)

add_test(NAME qaketerm-autostart-manager COMMAND qaketerm-autostart-manager-tests)


# The sample provider is development-only; never install it.
add_library(qaketerm-test-session-provider MODULE session_provider_test_plugin.cpp)
target_link_libraries(qaketerm-test-session-provider PRIVATE Qt6::Widgets)
set_target_properties(qaketerm-test-session-provider PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/session-providers")

add_executable(qaketerm-session-provider-tests
    tst_session_providers.cpp
    ../src/session/SessionProvider.h
    ../src/session/SessionProviderRegistry.cpp
    ../src/session/SessionProviderRegistry.h
    ../src/session/SessionPage.cpp
    ../src/session/SessionPage.h)
target_link_libraries(qaketerm-session-provider-tests PRIVATE Qt6::Widgets Qt6::Test)
add_dependencies(qaketerm-session-provider-tests qaketerm-test-session-provider)
add_test(NAME qaketerm-session-providers COMMAND qaketerm-session-provider-tests)
set_tests_properties(qaketerm-session-providers PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
