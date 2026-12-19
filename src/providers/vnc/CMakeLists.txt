find_package(Qt6 6.6 REQUIRED COMPONENTS Network)
find_package(Threads REQUIRED)
find_package(ZLIB REQUIRED)

# Build upstream from an immutable revision, not a distro libvncclient.
# Keep upstream tests, server, examples and install rules out of the core build.
include(FetchContent)
FetchContent_Declare(qaketerm_libvncserver
    GIT_REPOSITORY https://github.com/LibVNC/libvncserver.git
    GIT_TAG f4c879641719d4d88c6fbc8ffbd4ac8790a97ac6
    GIT_SUBMODULES ""
    GIT_SUBMODULES_RECURSE FALSE
    UPDATE_DISCONNECTED TRUE
    # Deliberately do not auto-add the upstream project. Add it below with
    # EXCLUDE_FROM_ALL (compatible with the project's CMake 3.25 minimum).
    SOURCE_SUBDIR _qaketerm_no_auto_add)
FetchContent_MakeAvailable(qaketerm_libvncserver)

function(qaketerm_add_bundled_vnc)
    set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    set(CMAKE_AUTOMOC OFF)
    set(CMAKE_AUTOUIC OFF)
    set(CMAKE_AUTORCC OFF)
    set(BUILD_SHARED_LIBS OFF)
    set(WITH_ZLIB ON)
    set(WITH_LIBVNCCLIENT ON)
    set(WITH_LIBVNCSERVER OFF)
    foreach(feature EXAMPLES TESTS QT SDL GTK LIBSSHTUNNEL SYSTEMD FFMPEG
                    XCB WEBSOCKETS SASL TIGHTVNC_FILETRANSFER GNUTLS OPENSSL GCRYPT PNG LZO)
        set(WITH_${feature} OFF)
    endforeach()
    set(LIBVNCSERVER_INSTALL OFF)
    add_subdirectory("${qaketerm_libvncserver_SOURCE_DIR}"
                     "${qaketerm_libvncserver_BINARY_DIR}" EXCLUDE_FROM_ALL)
    # Upstream adds include paths directory-locally, not to its target.
    target_include_directories(vncclient PUBLIC
        "${qaketerm_libvncserver_SOURCE_DIR}/include"
        "${qaketerm_libvncserver_BINARY_DIR}/include")
    # Hide the bundled library's C symbols from other providers.
    set_target_properties(vncclient PROPERTIES C_VISIBILITY_PRESET hidden)
endfunction()
qaketerm_add_bundled_vnc()

add_library(qaketerm-vnc-provider MODULE VncProvider.cpp VncWorker.cpp VncWorker.h VncOptions.h VncInput.h)
target_link_libraries(qaketerm-vnc-provider PRIVATE Qt6::Widgets Qt6::DBus Qt6::Network Threads::Threads vncclient)
set_target_properties(qaketerm-vnc-provider PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    AUTOMOC_PATH_PREFIX ON
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/session-providers")
install(TARGETS qaketerm-vnc-provider
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}/qaketerm/providers"
    COMPONENT vnc-provider EXCLUDE_FROM_ALL)
install(FILES "${qaketerm_libvncserver_SOURCE_DIR}/COPYING"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/qaketerm/licenses"
    RENAME LibVNCServer-COPYING
    COMPONENT vnc-provider EXCLUDE_FROM_ALL)

if(BUILD_TESTING)
    add_executable(qaketerm-vnc-options-test tst_vnc_options.cpp)
    target_link_libraries(qaketerm-vnc-options-test PRIVATE Qt6::Widgets Qt6::Network vncclient)
    set_target_properties(qaketerm-vnc-options-test PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME qaketerm-vnc-options COMMAND qaketerm-vnc-options-test)
    set_tests_properties(qaketerm-vnc-options PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 20)

    add_executable(qaketerm-vnc-plugin-test tst_vnc_plugin.cpp)
    target_link_libraries(qaketerm-vnc-plugin-test PRIVATE Qt6::Widgets)
    set_target_properties(qaketerm-vnc-plugin-test PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_dependencies(qaketerm-vnc-plugin-test qaketerm-vnc-provider)
    add_test(NAME qaketerm-vnc-plugin COMMAND qaketerm-vnc-plugin-test $<TARGET_FILE:qaketerm-vnc-provider>)
    set_tests_properties(qaketerm-vnc-plugin PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 20)

    add_executable(qaketerm-vnc-worker-test tst_vnc_worker.cpp VncWorker.cpp)
    target_link_libraries(qaketerm-vnc-worker-test PRIVATE Qt6::Gui Qt6::Network Threads::Threads vncclient)
    set_target_properties(qaketerm-vnc-worker-test PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME qaketerm-vnc-worker COMMAND qaketerm-vnc-worker-test)
    set_tests_properties(qaketerm-vnc-worker PROPERTIES TIMEOUT 25)
endif()
