cmake_minimum_required(VERSION 3.21)
project(DNote VERSION 0.6.64 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

# Keep the version in a generated header included only by the few translation
# units that display it, so version bumps do not recompile the whole target.
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/DNoteVersion.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/DNoteVersion.h"
    @ONLY
)

set(DNOTE_QT_COMPONENTS Widgets Gui Core Network Sql Svg Test Qml Quick)
if(UNIX AND NOT APPLE)
    list(APPEND DNOTE_QT_COMPONENTS DBus)
    find_package(X11 REQUIRED)
elseif(WIN32)
    # Windows has no X11/D-Bus; desktop integration uses Win32 and Qt APIs.
else()
    message(FATAL_ERROR "DNote currently supports Linux X11 and Windows only")
endif()
find_package(Qt6 6.5 REQUIRED COMPONENTS ${DNOTE_QT_COMPONENTS})

option(DNOTE_BUILD_QML_PROBE "Build the independent QML probe target (dnote-qml-probe) and tst_qml_probe smoke test" ON)

add_subdirectory(third_party/tiny_log)

set(DNOTE_INCLUDE_DIRS
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/app
    ${CMAKE_CURRENT_SOURCE_DIR}/src/controller
    ${CMAKE_CURRENT_SOURCE_DIR}/src/model
    ${CMAKE_CURRENT_SOURCE_DIR}/src/platform
    ${CMAKE_CURRENT_SOURCE_DIR}/src/sync
    ${CMAKE_CURRENT_SOURCE_DIR}/src/update
    ${CMAKE_CURRENT_SOURCE_DIR}/src/util
)

if(UNIX AND NOT APPLE)
    set(DNOTE_PLATFORM_WINDOW_SOURCES
        src/platform/linux/X11Window.h
        src/platform/linux/X11Window.cpp
        src/platform/linux/X11WindowIntegration.cpp
        src/platform/linux/X11WindowIntegrationSupport.h
    )
    set(DNOTE_PLATFORM_SOURCES
        src/platform/linux/DBusMenu.cpp
        src/platform/linux/StatusNotifierItem.cpp
        src/platform/linux/SniTrayBackend.cpp
        src/platform/linux/X11GlobalHotkey.cpp
        src/platform/linux/FreedesktopNotification.cpp
        src/platform/linux/LinuxUserIdentity.cpp
        src/platform/linux/LinuxConsole.cpp
        src/platform/linux/LinuxUpdateInstaller.cpp
    )
elseif(WIN32)
    set(DNOTE_PLATFORM_WINDOW_SOURCES
        src/platform/windows/Win32WindowIntegration.cpp
        src/platform/windows/Win32WindowIntegrationSupport.h
    )
    set(DNOTE_PLATFORM_SOURCES
        src/platform/windows/Win32GlobalHotkey.cpp
        src/platform/windows/WindowsTrayBackend.cpp
        src/platform/windows/WindowsNotification.cpp
        src/platform/windows/WindowsUserIdentity.cpp
        src/platform/windows/WindowsConsole.cpp
        src/platform/windows/WindowsUpdateInstaller.cpp
    )
endif()

add_library(dnote_platform_window STATIC
    ${DNOTE_PLATFORM_WINDOW_SOURCES}
    src/platform/WindowIntegration.h
)
target_include_directories(dnote_platform_window PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(dnote_platform_window PUBLIC Qt6::Gui Qt6::Core)
if(UNIX AND NOT APPLE)
    target_link_libraries(dnote_platform_window PUBLIC X11::X11)
elseif(WIN32)
    target_link_libraries(dnote_platform_window PUBLIC user32 shell32 advapi32)
    target_compile_definitions(dnote_platform_window PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

add_library(dnote_platform STATIC
    ${DNOTE_PLATFORM_SOURCES}
    src/platform/Console.h
    src/platform/Notification.h
    src/platform/GlobalHotkey.h
    src/platform/TrayBackend.h
    src/platform/UserIdentity.h
    src/platform/update/UpdateInstaller.h
)
target_include_directories(dnote_platform PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(dnote_platform PUBLIC
    dnote_platform_window
    Qt6::Widgets
    Qt6::Gui
    Qt6::Core
)
if(UNIX AND NOT APPLE)
    target_link_libraries(dnote_platform PUBLIC Qt6::DBus X11::X11)
elseif(WIN32)
    target_link_libraries(dnote_platform PUBLIC user32 shell32 advapi32)
    target_compile_definitions(dnote_platform PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

add_library(dnote_util STATIC
    src/util/Logging.cpp
    src/util/Paths.cpp
)
target_include_directories(dnote_util PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(dnote_util PUBLIC Qt6::Core PRIVATE tiny_log)

add_library(dnote_model STATIC
    src/model/Note.cpp
    src/model/NoteStore.cpp
    src/model/Settings.cpp
    src/model/SqliteConnection.cpp
    src/controller/ReminderScheduler.cpp
)
target_include_directories(dnote_model PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(dnote_model PUBLIC dnote_util Qt6::Core Qt6::Gui Qt6::Sql)

add_library(dnote_theme STATIC
    src/theme/Theme.h
    src/theme/Theme.cpp
)
target_include_directories(dnote_theme PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(dnote_theme PUBLIC Qt6::Gui Qt6::Core)

add_library(dnote_ai STATIC
    src/ai/AiPrompts.cpp
    src/ai/AiSelectionStore.cpp
    src/ai/AiClient.cpp
    src/ai/OpenCodeConfig.cpp
)
target_include_directories(dnote_ai PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(dnote_ai PUBLIC dnote_util Qt6::Core Qt6::Network)

add_library(dnote_ai_controller STATIC
    src/controller/AiController.h
    src/controller/AiController.cpp
)
target_include_directories(dnote_ai_controller PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(dnote_ai_controller PUBLIC dnote_ai Qt6::Core)

add_library(dnote_memory STATIC
    src/memory/MemoryExtractor.cpp
    src/memory/MemoryPrompts.cpp
    src/memory/MemoryQuery.cpp
    src/memory/MemoryRecall.cpp
    src/memory/MemoryStore.cpp
)
target_include_directories(dnote_memory PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(dnote_memory PUBLIC dnote_model dnote_ai Qt6::Core Qt6::Network Qt6::Sql)

add_library(dnote_sync STATIC
    src/sync/CloudSnapshotCodec.cpp
    src/sync/CloudSnapshotStore.cpp
    src/sync/CloudSyncState.cpp
    src/sync/CloudSyncService.cpp
)
target_include_directories(dnote_sync PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_include_directories(dnote_sync PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(dnote_sync PUBLIC dnote_model dnote_memory Qt6::Core Qt6::Network Qt6::Sql)

add_library(dnote_update STATIC
    src/update/UpdateManifestParser.cpp
    src/update/UpdatePackageVerifier.cpp
    src/update/UpdateService.cpp
    src/update/VersionComparator.cpp
)
target_include_directories(dnote_update PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(dnote_update PUBLIC Qt6::Core Qt6::Network)

set(DNOTE_APP_SOURCES
    resources/dnote.qrc
    src/app/AppController.cpp
    src/app/SingleInstance.cpp
    src/app/SmokeTest.cpp
    src/app/TrayController.cpp
    src/controller/MarkdownTransfer.cpp
    src/controller/NoteManager.cpp
)
add_executable(DNote
    ${DNOTE_APP_SOURCES}
    src/main.cpp
)
target_link_libraries(DNote PRIVATE
    dnote_platform
    dnote_model
    dnote_theme
    dnote_ai
    dnote_ai_controller
    dnote_memory
    dnote_sync
    dnote_update
    Qt6::Widgets
    Qt6::Gui
    Qt6::Core
    Qt6::Network
    Qt6::Svg
)
target_include_directories(DNote PRIVATE
    ${DNOTE_INCLUDE_DIRS}
    ${CMAKE_CURRENT_BINARY_DIR}/generated
)
if(WIN32)
    # Ship a GUI-subsystem executable so double-clicking DNote does not open a
    # console window; main.cpp reattaches to a parent terminal for CLI usage.
    target_sources(DNote PRIVATE resources/dnote.rc)
    set_target_properties(DNote PROPERTIES WIN32_EXECUTABLE TRUE)
    target_link_libraries(DNote PRIVATE Qt6::EntryPointPrivate)
endif()

set_source_files_properties(src/qml/theme/Theme.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE
    QT_RESOURCE_ALIAS "theme/Theme.qml")
set_source_files_properties(src/qml/components/GlassCard.qml PROPERTIES
    QT_RESOURCE_ALIAS "components/GlassCard.qml")
set_source_files_properties(src/qml/windows/RecallWindow.qml PROPERTIES
    QT_RESOURCE_ALIAS "windows/RecallWindow.qml")

set(DNOTE_QML_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/qml-module")
file(MAKE_DIRECTORY "${DNOTE_QML_OUTPUT_DIR}")
qt_add_library(dnote_qml STATIC)
qt_add_qml_module(dnote_qml
    URI DNote.Ui
    VERSION 1.0
    RESOURCE_PREFIX "/qt/qml"
    OUTPUT_DIRECTORY "${DNOTE_QML_OUTPUT_DIR}"
    QML_FILES
        src/qml/theme/Theme.qml
        src/qml/components/GlassCard.qml
        src/qml/windows/RecallWindow.qml
)
target_link_libraries(dnote_qml PUBLIC Qt6::Qml Qt6::Quick Qt6::Gui Qt6::Core)

add_library(dnote_icon_image_provider STATIC
    src/shell/note/NoteIconImageProvider.h
    src/shell/note/NoteIconImageProvider.cpp
)
target_include_directories(dnote_icon_image_provider PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shell/note
)
target_link_libraries(dnote_icon_image_provider PUBLIC
    Qt6::Qml
    Qt6::Quick
    Qt6::Gui
    Qt6::Core
    Qt6::Svg
)

add_library(dnote_qml_shell STATIC
    src/shell/RecallViewModel.h
    src/shell/RecallViewModel.cpp
    src/shell/QmlRecallWindow.h
    src/shell/QmlRecallWindow.cpp
)
target_include_directories(dnote_qml_shell PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shell
)
target_link_libraries(dnote_qml_shell PUBLIC
    dnote_qml
    dnote_qmlplugin
    Qt6::Qml
    Qt6::Quick
    Qt6::Gui
    Qt6::Core
)

add_library(dnote_editor STATIC
    src/editor/NoteEditorMetrics.h
    src/editor/NoteDocumentCore.h
    src/editor/NoteDocumentCore.cpp
    src/editor/NoteDocumentCoreInput.cpp
    src/editor/NoteEditorItem.h
    src/editor/NoteEditorItem.cpp
)
target_include_directories(dnote_editor PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/editor
)
target_link_libraries(dnote_editor PUBLIC
    dnote_theme
    Qt6::Quick
    Qt6::Qml
    Qt6::Gui
    Qt6::Core
)

add_executable(tst_qml_editor_parity
    tests/tst_qml_editor_parity.cpp
    resources/dnote.qrc
)
target_include_directories(tst_qml_editor_parity PRIVATE ${DNOTE_INCLUDE_DIRS})
target_link_libraries(tst_qml_editor_parity PRIVATE
    dnote_editor
    Qt6::Test
    Qt6::Quick
    Qt6::Qml
)
add_test(NAME tst_qml_editor_parity COMMAND tst_qml_editor_parity)
set_tests_properties(tst_qml_editor_parity PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")

add_executable(tst_qml_editor_item
    tests/tst_qml_editor_item.cpp
    resources/dnote.qrc
)
target_include_directories(tst_qml_editor_item PRIVATE ${DNOTE_INCLUDE_DIRS})
target_link_libraries(tst_qml_editor_item PRIVATE
    dnote_editor
    Qt6::Test
    Qt6::Quick
    Qt6::Qml
)
add_test(NAME tst_qml_editor_item COMMAND tst_qml_editor_item)
set_tests_properties(tst_qml_editor_item PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")

if(DNOTE_BUILD_QML_PROBE)
    # ProbeWindow.qml lives in its own module (URI DNote.Probe) and is linked
    # only into dnote-qml-probe; it must never enter DNote.Ui or the DNote binary.
    set(DNOTE_PROBE_QML_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/qml-module-probe")
    file(MAKE_DIRECTORY "${DNOTE_PROBE_QML_OUTPUT_DIR}")
    set_source_files_properties(src/qml-probe/ProbeWindow.qml PROPERTIES
        QT_RESOURCE_ALIAS "ProbeWindow.qml")
    qt_add_library(dnote_qml_probe STATIC)
    qt_add_qml_module(dnote_qml_probe
        URI DNote.Probe
        VERSION 1.0
        RESOURCE_PREFIX "/qt/qml"
        OUTPUT_DIRECTORY "${DNOTE_PROBE_QML_OUTPUT_DIR}"
        QML_FILES
            src/qml-probe/ProbeWindow.qml
    )
    target_link_libraries(dnote_qml_probe PUBLIC
        dnote_qml
        dnote_qmlplugin
        Qt6::Qml
        Qt6::Quick
        Qt6::Gui
        Qt6::Core
    )

    qt_add_executable(dnote-qml-probe src/shell/QmlProbeMain.cpp)
    target_link_libraries(dnote-qml-probe PRIVATE
        dnote_qml_probe
        dnote_qml_probeplugin
        dnote_qml
        dnote_qmlplugin
        dnote_platform_window
        Qt6::Qml
        Qt6::Quick
        Qt6::Gui
        Qt6::Core
    )
    target_include_directories(dnote-qml-probe PRIVATE ${DNOTE_INCLUDE_DIRS})
endif()

add_executable(tst_qml_recall tests/tst_qml_recall.cpp)
target_link_libraries(tst_qml_recall PRIVATE
    dnote_qml_shell
    Qt6::Qml
    Qt6::Quick
    Qt6::Test
)
target_include_directories(tst_qml_recall PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_qml_recall COMMAND tst_qml_recall)
set_tests_properties(tst_qml_recall PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")

function(dnote_add_qml_submodule target uri qml_dir shell_dir test_name test_file)
    file(GLOB qml_files CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/${qml_dir}/*.qml")
    foreach(qml_file IN LISTS qml_files)
        get_filename_component(qml_name "${qml_file}" NAME)
        set_source_files_properties("${qml_file}" PROPERTIES
            QT_RESOURCE_ALIAS "${qml_name}")
    endforeach()
    set(out_dir "${CMAKE_CURRENT_BINARY_DIR}/qml-module-${target}")
    file(MAKE_DIRECTORY "${out_dir}")
    qt_add_library(${target} STATIC)
    qt_add_qml_module(${target}
        URI ${uri}
        VERSION 1.0
        RESOURCE_PREFIX "/qt/qml"
        OUTPUT_DIRECTORY "${out_dir}"
        QML_FILES ${qml_files}
    )
    target_link_libraries(${target} PUBLIC
        Qt6::Qml Qt6::Quick Qt6::Gui Qt6::Core)

    file(GLOB shell_sources CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/${shell_dir}/*.cpp")
    file(GLOB shell_headers CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/${shell_dir}/*.h")
    # The note icon image provider is shared with the preferences window via
    # the dedicated dnote_icon_image_provider library.
    list(FILTER shell_sources EXCLUDE REGEX "[/\\\\]NoteIconImageProvider\\.cpp$")
    list(FILTER shell_headers EXCLUDE REGEX "[/\\\\]NoteIconImageProvider\\.h$")
    add_library(${target}_shell STATIC ${shell_sources} ${shell_headers})
    target_include_directories(${target}_shell PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/src/shell
        ${CMAKE_CURRENT_SOURCE_DIR}/${shell_dir}
    )
    target_link_libraries(${target}_shell PUBLIC
        ${target}
        ${target}plugin
        dnote_qml
        dnote_qmlplugin
        Qt6::Qml
        Qt6::Quick
        Qt6::Gui
        Qt6::Core
    )

    add_executable(${test_name} ${test_file})
    target_link_libraries(${test_name} PRIVATE
        ${target}_shell
        Qt6::Qml
        Qt6::Quick
        Qt6::Test
    )
    target_include_directories(${test_name} PRIVATE ${DNOTE_INCLUDE_DIRS})
    add_test(NAME ${test_name} COMMAND ${test_name})
    set_tests_properties(${test_name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
endfunction()

dnote_add_qml_submodule(
    dnote_qml_library
    DNote.Ui.Library
    src/qml/windows/library
    src/shell/library
    tst_qml_library
    tests/tst_qml_library.cpp)
dnote_add_qml_submodule(
    dnote_qml_preferences
    DNote.Ui.Preferences
    src/qml/windows/preferences
    src/shell/preferences
    tst_qml_preferences
    tests/tst_qml_preferences.cpp)
target_link_libraries(dnote_qml_preferences_shell PUBLIC
    dnote_qml_library_shell
    dnote_qml_library
    dnote_qml_libraryplugin
    dnote_icon_image_provider
)
target_sources(tst_qml_preferences PRIVATE resources/dnote.qrc)
dnote_add_qml_submodule(
    dnote_qml_overlays
    DNote.Ui.Overlays
    src/qml/windows/overlays
    src/shell/overlays
    tst_qml_overlays
    tests/tst_qml_overlays.cpp)
target_link_libraries(dnote_qml_overlays_shell PUBLIC
    dnote_platform_window
)
dnote_add_qml_submodule(
    dnote_qml_dialogs
    DNote.Ui.Dialogs
    src/qml/windows/dialogs
    src/shell/dialogs
    tst_qml_dialogs
    tests/tst_qml_dialogs.cpp)
target_link_libraries(dnote_qml_dialogs_shell PUBLIC
    dnote_model
    dnote_theme
)

dnote_add_qml_submodule(
    dnote_qml_note
    DNote.Ui.Note
    src/qml/windows/note
    src/shell/note
    tst_qml_note_shell
    tests/tst_qml_note_shell.cpp)
target_sources(tst_qml_note_shell PRIVATE resources/dnote.qrc)
target_include_directories(dnote_qml_note_shell PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/editor
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shell/note
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shell/overlays
)
target_link_libraries(dnote_qml_note_shell PUBLIC
    dnote_icon_image_provider
    dnote_editor
    dnote_ai_controller
    dnote_ai
    dnote_qml_overlays_shell
    dnote_qml_overlays
    dnote_qml_overlaysplugin
    dnote_model
    dnote_theme
    dnote_platform_window
    Qt6::Svg
    Qt6::Quick
    Qt6::Qml
    Qt6::Gui
    Qt6::Core
)

add_library(dnote_qml_runtime STATIC
    src/shell/QmlAppRuntime.h
    src/shell/QmlAppRuntime.cpp
)
target_include_directories(dnote_qml_runtime PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shell
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shell/preferences
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shell/library
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shell/overlays
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shell/dialogs
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shell/note
    ${CMAKE_CURRENT_SOURCE_DIR}/src/editor
)
target_link_libraries(dnote_qml_runtime PUBLIC
    dnote_qml_preferences_shell
    dnote_qml_preferences
    dnote_qml_preferencesplugin
    dnote_qml_library_shell
    dnote_qml_library
    dnote_qml_libraryplugin
    dnote_qml_overlays_shell
    dnote_qml_overlays
    dnote_qml_overlaysplugin
    dnote_qml_dialogs_shell
    dnote_qml_dialogs
    dnote_qml_dialogsplugin
    dnote_qml_note_shell
    dnote_qml_note
    dnote_qml_noteplugin
    dnote_qml_shell
    dnote_qml
    dnote_qmlplugin
    Qt6::Qml
    Qt6::Quick
    Qt6::Gui
    Qt6::Core
)
target_link_libraries(DNote PRIVATE
    dnote_qml_runtime
    Qt6::Qml
    Qt6::Quick
)

add_executable(tst_qml_integration
    tests/tst_qml_integration.cpp
    ${DNOTE_APP_SOURCES}
)
target_include_directories(tst_qml_integration PRIVATE
    ${DNOTE_INCLUDE_DIRS}
    ${CMAKE_CURRENT_BINARY_DIR}/generated
)
target_link_libraries(tst_qml_integration PRIVATE
    dnote_qml_runtime
    dnote_platform
    dnote_model
    dnote_theme
    dnote_ai
    dnote_ai_controller
    dnote_memory
    dnote_sync
    dnote_update
    Qt6::Widgets
    Qt6::Gui
    Qt6::Core
    Qt6::Network
    Qt6::Svg
    Qt6::Test
)
add_test(NAME tst_qml_integration COMMAND tst_qml_integration)
set_tests_properties(tst_qml_integration PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")

enable_testing()

add_executable(tst_notestore tests/tst_notestore.cpp)
target_link_libraries(tst_notestore PRIVATE dnote_model Qt6::Test)
target_include_directories(tst_notestore PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_notestore COMMAND tst_notestore)

add_executable(tst_settings tests/tst_settings.cpp)
target_link_libraries(tst_settings PRIVATE dnote_model Qt6::Test)
target_include_directories(tst_settings PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_settings COMMAND tst_settings)

add_executable(tst_paths tests/tst_paths.cpp)
target_link_libraries(tst_paths PRIVATE dnote_util Qt6::Test)
target_include_directories(tst_paths PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_paths COMMAND tst_paths)

add_executable(tst_reminder tests/tst_reminder.cpp)
target_link_libraries(tst_reminder PRIVATE dnote_model Qt6::Test)
target_include_directories(tst_reminder PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_reminder COMMAND tst_reminder)

add_executable(tst_ai tests/tst_ai.cpp
    src/controller/AiController.cpp
)
target_link_libraries(tst_ai PRIVATE dnote_ai Qt6::Test)
target_include_directories(tst_ai PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_ai COMMAND tst_ai)

add_executable(tst_memory tests/tst_memory.cpp)
target_link_libraries(tst_memory PRIVATE dnote_memory dnote_model dnote_ai Qt6::Test)
target_include_directories(tst_memory PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_memory COMMAND tst_memory)

add_executable(tst_memory_recall tests/tst_memory_recall.cpp)
target_link_libraries(tst_memory_recall PRIVATE dnote_memory dnote_model dnote_ai Qt6::Test)
target_include_directories(tst_memory_recall PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_memory_recall COMMAND tst_memory_recall)

add_executable(tst_cloud tests/tst_cloud.cpp)
target_link_libraries(tst_cloud PRIVATE dnote_sync dnote_memory dnote_model dnote_ai Qt6::Test)
target_include_directories(tst_cloud PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_cloud COMMAND tst_cloud)

add_executable(tst_update tests/tst_update.cpp)
target_link_libraries(tst_update PRIVATE dnote_update Qt6::Test)
target_include_directories(tst_update PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_update COMMAND tst_update)

add_executable(tst_markdown_transfer tests/tst_markdown_transfer.cpp
    src/controller/MarkdownTransfer.cpp
)
target_link_libraries(tst_markdown_transfer PRIVATE
    dnote_editor
    dnote_model
    dnote_theme
    Qt6::Test
    Qt6::Quick
    Qt6::Qml
    Qt6::Gui
)
target_include_directories(tst_markdown_transfer PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_markdown_transfer COMMAND tst_markdown_transfer)
set_tests_properties(tst_markdown_transfer PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")

add_executable(tst_singleinstance tests/tst_singleinstance.cpp
    src/app/SingleInstance.cpp
)
target_link_libraries(tst_singleinstance PRIVATE Qt6::Core Qt6::Network Qt6::Test)
target_include_directories(tst_singleinstance PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_singleinstance COMMAND tst_singleinstance)

if(UNIX AND NOT APPLE)
    # The tray contract is verified offline: the test checks the wire signatures,
    # the layout mapping and the icon byte order without needing a session bus.
    add_executable(tst_tray tests/tst_tray.cpp
        src/platform/linux/DBusMenu.cpp
        src/platform/linux/StatusNotifierItem.cpp
    )
    target_link_libraries(tst_tray PRIVATE Qt6::Widgets Qt6::DBus Qt6::Test)
    target_include_directories(tst_tray PRIVATE ${DNOTE_INCLUDE_DIRS})
    add_test(NAME tst_tray COMMAND tst_tray)
    set_tests_properties(tst_tray PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

if(DNOTE_BUILD_QML_PROBE)
    add_test(NAME tst_qml_probe COMMAND dnote-qml-probe --smoke)
    set_tests_properties(tst_qml_probe PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
endif()

if(UNIX AND NOT APPLE)
    include(GNUInstallDirs)

    install(TARGETS DNote RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES data/dnote.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES data/dnote.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
    # docs/README.md is the DNote user documentation; the repository root README
    # describes this branch only and is not installed.
    install(DIRECTORY docs/ DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/dnote)

    set(CPACK_PACKAGE_NAME "dnote")
    set(CPACK_PACKAGE_VENDOR "DNote")
    set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "DNote desktop sticky notes")
    set(CPACK_PACKAGE_CONTACT "wangda <wangda@uniontech.com>")
    set(CPACK_DEBIAN_PACKAGE_MAINTAINER "wangda <wangda@uniontech.com>")
    set(CPACK_DEBIAN_PACKAGE_SECTION "utils")
    set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    set(DNOTE_DEB_DEPENDS "libqt6sql6-sqlite")
    list(APPEND DNOTE_DEB_DEPENDS
        qml6-module-qtqml
        qml6-module-qtqml-models
        qml6-module-qtquick
        qml6-module-qtquick-effects
        qml6-module-qtquick-layouts
        qml6-module-qtquick-window
    )
    string(JOIN ", " DNOTE_DEB_DEPENDS_STRING ${DNOTE_DEB_DEPENDS})
    set(CPACK_DEBIAN_PACKAGE_DEPENDS "${DNOTE_DEB_DEPENDS_STRING}")
    set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
    set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
    set(CPACK_GENERATOR "DEB")
    include(CPack)
endif()
