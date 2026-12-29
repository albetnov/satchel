cmake_minimum_required(VERSION 3.29)
# The linker type is consumed during project()'s compiler test, before any
# post-project() guard can run. A build tree configured on Unix caches
# CMAKE_LINKER_TYPE=MOLD; reusing it with MSVC (e.g. `cmake --preset
# dev-windows` in build/dev) then fails inside CMakeTestCXXCompiler with
# "LINKER_TYPE 'MOLD' is unknown". Clear that poisoned cache entry here,
# before project(), and default the type per-compiler when unset.
if(CMAKE_LINKER_TYPE STREQUAL "MOLD" AND (CMAKE_CXX_COMPILER_ID STREQUAL "MSVC" OR CMAKE_HOST_SYSTEM_NAME STREQUAL "Windows"))
    unset(CMAKE_LINKER_TYPE CACHE)
    message(STATUS "Cleared cached CMAKE_LINKER_TYPE=MOLD (unsupported by MSVC); using default linker")
endif()
project(Satchel VERSION 0.2.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if((NOT DEFINED CACHE{CMAKE_LINKER_TYPE} OR CMAKE_LINKER_TYPE STREQUAL "") AND NOT MSVC)
    set(CMAKE_LINKER_TYPE MOLD CACHE STRING "Linker type; unset/empty defaults to MOLD off MSVC, empty on MSVC")
endif()
if(MSVC AND CMAKE_LINKER_TYPE STREQUAL "MOLD")
    message(FATAL_ERROR
        "CMAKE_LINKER_TYPE=MOLD is not supported for MSVC (mold is an ELF linker). "
        "Use a preset without MOLD (dev, release, dev-windows, release-windows), "
        "or set CMAKE_LINKER_TYPE to empty for the default link.exe.")
endif()
option(ENABLE_ASAN "Build with AddressSanitizer" OFF)
if(ENABLE_ASAN)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$" OR MSVC)
        message(FATAL_ERROR "AddressSanitizer requires GCC or Clang with GNU-style options")
    endif()
    add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address)
endif()
if(WIN32 AND NOT Qt6_FOUND AND NOT DEFINED ENV{QT_DIR} AND NOT DEFINED ENV{CMAKE_PREFIX_PATH})
    message(FATAL_ERROR
        "Qt 6.8+ not found and QT_DIR is unset. The dev-windows/release-windows presets "
        "pass CMAKE_PREFIX_PATH=\$env{QT_DIR}; set QT_DIR to your Qt install prefix "
        "(e.g. C:\\Qt\\6.8.3\\msvc2022_64) and re-run, or pass -DCMAKE_PREFIX_PATH=<prefix>.")
endif()
find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2 Network Concurrent Xml Sql)
if(NOT WIN32)
    find_package(Qt6Keychain QUIET)
endif()
if(NOT TARGET Qt6Keychain::Qt6Keychain)
    include(FetchContent)
    if(DEFINED BUILD_TESTING)
        set(_satchel_build_testing ${BUILD_TESTING})
    else()
        set(_satchel_build_testing ON)
    endif()
    set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(BUILD_WITH_QT5 OFF CACHE BOOL "" FORCE)
    set(BUILD_TRANSLATIONS OFF CACHE BOOL "" FORCE)
    set(BUILD_TEST_APPLICATION OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(qtkeychain
        URL https://github.com/frankosterfeld/qtkeychain/archive/refs/tags/0.18.0.tar.gz
        URL_HASH SHA256=837af59f2b950760a73eff81ccae817f7d3051183b447438dc610bb984a41691
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(qtkeychain)
    set(BUILD_TESTING ${_satchel_build_testing} CACHE BOOL "" FORCE)
    if(TARGET qt6keychain AND NOT TARGET Qt6Keychain::Qt6Keychain)
        add_library(Qt6Keychain::Qt6Keychain ALIAS qt6keychain)
    endif()
endif()
if(NOT TARGET Qt6Keychain::Qt6Keychain)
    message(FATAL_ERROR "QtKeychain was not found and could not be built.")
endif()
if(WIN32 AND TARGET qt6keychain)
    # windeployqt treats Qt6*.dll as a Qt module and expects it in Qt's bin
    # directory. Rename the bundled DLL so it is handled as a local runtime.
    set_target_properties(qt6keychain PROPERTIES OUTPUT_NAME "SatchelKeychain")
endif()
# Qt's WebP image plugin (qwebp) dynamically loads libwebp at runtime; nothing
# in this target links it, so CMake cannot know to deploy it. Optional at
# configure time: when found (e.g. via vcpkg) it is linked below so
# libwebp*.dll ships beside the exe; when absent the build still succeeds
# and packaging/windows/deploy.ps1 / CI copy the runtime at deploy time.
find_package(WebP)
find_package(LibArchive REQUIRED)
if(NOT TARGET LibArchive::LibArchive AND TARGET libarchive::libarchive)
    # vcpkg names its imported target libarchive::libarchive.
    add_library(LibArchive::LibArchive INTERFACE IMPORTED GLOBAL)
    target_link_libraries(LibArchive::LibArchive INTERFACE libarchive::libarchive)
endif()
qt_standard_project_setup(REQUIRES 6.8)
set(APP_CPP_SOURCES
    src/app/diagnostics/DiagnosticTypes.h
    src/app/diagnostics/DiagnosticCollector.h
    src/app/diagnostics/Collectors.h
    src/app/diagnostics/Collectors.cpp
    src/app/diagnostics/ScriptHookTraceParser.h
    src/app/diagnostics/ScriptHookTraceParser.cpp
    src/app/diagnostics/DiagnosticCorrelator.h
    src/app/diagnostics/DiagnosticCorrelator.cpp
    src/app/diagnostics/ExceptionReporter.h
    src/app/diagnostics/ExceptionReporter.cpp
    src/app/diagnostics/DiagnosticReportJson.h
    src/app/diagnostics/DiagnosticReportJson.cpp
    src/app/diagnostics/DiagnosticMain.h
    src/app/diagnostics/DiagnosticMain.cpp
    src/app/diagnostics/ExceptionReporterController.cpp
    src/app/diagnostics/ExceptionReporterController.h
    src/app/main.cpp
    src/app/NxmLinkServer.cpp
    src/app/NxmLinkServer.h
    src/app/VisualReviewCapture.cpp
    src/app/VisualReviewCapture.h
    src/app/browse/BrowseController.cpp
    src/app/browse/BrowseController.h
    src/app/game/AppSettings.cpp
    src/app/game/AppSettings.h
    src/app/game/GameLocator.cpp
    src/app/game/GameLocator.h
    src/app/game/GameLaunchController.cpp
    src/app/game/GameLaunchController.h
    src/app/game/GameSetup.cpp
    src/app/game/GameSetup.h
    src/app/dependencies/DependencyInstaller.cpp
    src/app/dependencies/DependencyInstaller.h
    src/app/dependencies/DependencyController.cpp
    src/app/dependencies/DependencyController.h
    src/app/dependencies/DependencyScanStore.cpp
    src/app/dependencies/DependencyScanStore.h
    src/app/dependencies/DependencyInstallPlan.h
    src/app/dependencies/ArchiveExtractor.h
    src/app/dependencies/FileTransaction.h
    src/app/dependencies/OptiScalerReleaseDownloader.h
    src/app/dependencies/UltimateAsiLoaderDownloader.h
    src/app/dependencies/PackageLayout.h
    src/app/dependencies/ArchiveExtractor.cpp
    src/app/dependencies/DependencyScanResult.cpp
    src/app/dependencies/DependencyScanResult.h
    src/app/dependencies/DependencyScanner.cpp
    src/app/dependencies/DependencyScanner.h
    src/app/dependencies/FileTransaction.cpp
    src/app/dependencies/OptiScalerReleaseDownloader.cpp
    src/app/dependencies/UltimateAsiLoaderDownloader.cpp
    src/app/dependencies/PackageLayout.cpp
    src/app/mods/ModComponents.h
    src/app/mods/ModController.cpp
    src/app/mods/ModController.h
    src/app/mods/ModCatalogStore.cpp
    src/app/mods/ModCatalogStore.h
    src/app/mods/ModDeletionService.cpp
    src/app/mods/ModDeletionService.h
    src/app/mods/ModPackageService.cpp
    src/app/mods/ModPackageService.h
    src/app/mods/PluginService.cpp
    src/app/mods/PluginService.h
    src/app/mods/FomodInstaller.cpp
    src/app/mods/FomodInstaller.h
    src/app/mods/ModScanner.cpp
    src/app/mods/ModScanner.h
    src/app/mods/LmlCatalog.cpp
    src/app/mods/LmlCatalog.h
    src/app/conflicts/ConflictScanTypes.h
    src/app/conflicts/ConflictController.cpp
    src/app/conflicts/ConflictController.h
    src/app/conflicts/ConflictScanMain.cpp
    src/app/conflicts/ConflictScanMain.h
    src/app/conflicts/ConflictScanner.cpp
    src/app/conflicts/ConflictScanner.h
    src/app/conflicts/ModDiscovery.cpp
    src/app/conflicts/ModDiscovery.h
    src/app/conflicts/LmlManifestParser.cpp
    src/app/conflicts/LmlManifestParser.h
    src/app/conflicts/ResourceResolver.cpp
    src/app/conflicts/ResourceResolver.h
    src/app/conflicts/ConflictAnalyzer.cpp
    src/app/conflicts/ConflictAnalyzer.h
    src/app/storage/AppDatabase.cpp
    src/app/storage/AppDatabase.h
    src/app/storage/KeychainSecretStore.cpp
    src/app/storage/KeychainSecretStore.h
    src/app/storage/LegacyIniMigration.cpp
    src/app/storage/LegacyIniMigration.h
    src/app/storage/SecretStore.h
    src/app/ini/IniParser.cpp
    src/app/ini/IniParser.h
    src/app/mods/ModFileController.cpp
    src/app/mods/ModFileController.h
    src/app/nexus/NexusModsController.cpp
    src/app/nexus/NexusModsControllerDownload.cpp
    src/app/nexus/NexusModsControllerParsing.cpp
    src/app/nexus/NexusModsControllerVisualReview.cpp
    src/app/nexus/NexusModsController.h
    src/app/nexus/DownloadLibraryStore.cpp
    src/app/nexus/DownloadLibraryStore.h
    src/app/nexus/NexusSaveMetadata.h
    src/app/saves/SaveManagerController.cpp
    src/app/saves/SaveManagerController.h
)
qt_add_executable(satchel ${APP_CPP_SOURCES})
target_compile_definitions(satchel PRIVATE SATCHEL_VERSION="${PROJECT_VERSION}")
if(MSVC)
    target_compile_options(satchel PRIVATE /W4 /we4996)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(satchel PRIVATE
        -Wall -Wextra -Wpedantic -Werror=deprecated-declarations
    )
endif()
set_target_properties(satchel PROPERTIES
    WIN32_EXECUTABLE TRUE
)
if(WIN32)
    set_target_properties(satchel PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
else()
    set_target_properties(satchel PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/bin/$<0:>"
    )
endif()
file(GLOB_RECURSE THIRD_PARTY_LICENSES CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
    "assets/licenses/*.txt")
foreach(required_notice IN ITEMS
    assets/licenses/qt/LGPL-3.0-only.txt
    assets/licenses/qt/GPL-3.0-only.txt
    assets/licenses/libarchive/BSD-2-Clause.txt
    assets/licenses/libarchive/BSD-4-Clause-UC.txt
    assets/licenses/qtkeychain/BSD-3-Clause.txt
)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${required_notice}")
        message(FATAL_ERROR "Missing bundled license notice: ${required_notice}")
    endif()
endforeach()
set(_satchel_qml_no_import_scan)
if(NOT WIN32)
    # Linux packaging uses linuxdeploy; Windows uses Qt's QML deploy script,
    # which requires the QML import scan data to be generated.
    set(_satchel_qml_no_import_scan NO_IMPORT_SCAN)
endif()
qt_add_qml_module(satchel
    URI Satchel
    VERSION 1.0
    ${_satchel_qml_no_import_scan}
    QML_FILES
        src/app/Main.qml
        src/app/Theme.qml
        src/app/components/ActionButton.qml
        src/app/components/Caption.qml
        src/app/components/CrashReportDialog.qml
        src/app/components/GameSessionDialogs.qml
        src/app/components/AppStatusBar.qml
        src/app/components/Field.qml
        src/app/components/GameFolderSetup.qml
        src/app/components/Heading.qml
        src/app/components/NexusDescriptionReader.qml
        src/app/components/Rule.qml
        src/app/components/RunSplitButton.qml
        src/app/components/RunConfigurationDialog.qml
        src/app/components/Sidebar.qml
        src/app/components/Tag.qml
        src/app/components/UnsavedChangesDialog.qml
        src/app/pages/DependenciesPage.qml
        src/app/pages/DiscoveryPage.qml
        src/app/pages/DownloadsPage.qml
        src/app/pages/downloads/components/ArchiveCleanupTile.qml
        src/app/pages/discovery/components/DiscoveryModDetail.qml
        src/app/pages/discovery/components/NexusApiKeyBanner.qml
        src/app/pages/ConflictScannerPage.qml
        src/app/pages/ExceptionReporterPage.qml
        src/app/pages/SaveManagerPage.qml
        src/app/pages/diagnostics/components/ExceptionFindingDetail.qml
        src/app/pages/conflicts/components/ConflictFindingRow.qml
        src/app/pages/conflicts/components/ConflictFindingDetail.qml
        src/app/pages/conflicts/components/ConflictWarningList.qml
        src/app/pages/AboutPage.qml
        src/app/pages/InventoryPage.qml
        src/app/pages/dependencies/components/DependencyToolCard.qml
        src/app/pages/dependencies/components/DependencyCatalog.qml
        src/app/pages/dependencies/components/DependencyInstallFlow.qml
        src/app/pages/dependencies/components/LmlCard.qml
        src/app/pages/dependencies/components/OptiScalerCard.qml
        src/app/pages/dependencies/components/ScriptHookCard.qml
        src/app/pages/dependencies/components/UltimateAsiLoaderCard.qml
        src/app/pages/inventory/components/Configuration.qml
        src/app/pages/inventory/components/BrowseModule.qml
        src/app/pages/inventory/components/DeleteModAction.qml
        src/app/pages/inventory/components/DeleteModDialog.qml
        src/app/pages/inventory/components/Logs.qml
        src/app/pages/inventory/components/ModDetail.qml
        src/app/pages/inventory/components/ModList.qml
        src/app/pages/inventory/components/ModItemTile.qml
        src/app/pages/inventory/components/PresetManager.qml
        src/app/pages/inventory/components/PresetList.qml
        src/app/pages/inventory/components/PresetMemberSelection.qml
        src/app/pages/inventory/components/PresetStateDialog.qml
        src/app/pages/inventory/components/Overview.qml
        src/app/pages/inventory/components/PackageImport.qml
        src/app/pages/inventory/components/PackageTree.qml
        src/app/pages/inventory/components/PluginWorkspace.qml
        src/app/pages/inventory/components/ModTargetSelector.qml
        src/app/pages/inventory/components/PluginMappingEditor.qml
    RESOURCES LICENSE assets/fonts/FiraSansCondensed-Bold.ttf assets/fonts/OFL.txt assets/icon.png ${THIRD_PARTY_LICENSES}
)
target_link_libraries(satchel PRIVATE Qt6::Quick Qt6::QuickControls2 Qt6::Network Qt6::Concurrent Qt6::Xml Qt6::Sql Qt6Keychain::Qt6Keychain LibArchive::LibArchive)
if(TARGET WebP::webp)
    # Link (but never call) so libwebp*.dll is installed alongside the exe and
    # Qt's qwebp plugin can load it at runtime.
    target_link_libraries(satchel PRIVATE WebP::webp)
    foreach(_satchel_webp_target IN ITEMS WebP::libwebpmux WebP::webpdemux)
        if(TARGET ${_satchel_webp_target})
            target_link_libraries(satchel PRIVATE ${_satchel_webp_target})
        endif()
    endforeach()
endif()
if(WIN32)
    # QtKeychain is built from source when no system package exists; copy its
    # DLL beside the executable for in-tree runs. Packaging uses the install
    # rules below.
    if(TARGET qt6keychain)
        set(_satchel_qtkeychain_target qt6keychain)
    elseif(TARGET Qt6Keychain::Qt6Keychain)
        set(_satchel_qtkeychain_target Qt6Keychain::Qt6Keychain)
    endif()
    if(_satchel_qtkeychain_target)
        add_custom_command(TARGET satchel POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:${_satchel_qtkeychain_target}>" "$<TARGET_FILE_DIR:satchel>"
            VERBATIM)
    endif()

    install(TARGETS satchel
        RUNTIME_DEPENDENCY_SET satchel_runtime
        RUNTIME DESTINATION .)
    if(TARGET qt6keychain)
        install(TARGETS qt6keychain
            RUNTIME_DEPENDENCY_SET satchel_runtime
            RUNTIME DESTINATION .)
    elseif(TARGET Qt6Keychain::Qt6Keychain)
        install(IMPORTED_RUNTIME_ARTIFACTS Qt6Keychain::Qt6Keychain
            RUNTIME DESTINATION .)
    endif()

    set(_satchel_vcpkg_bin "${CMAKE_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/bin")
    if(VCPKG_INSTALLED_DIR)
        set(_satchel_vcpkg_bin "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/bin")
    endif()
    set(_satchel_runtime_directories
        "${_satchel_vcpkg_bin}"
        "$<TARGET_FILE_DIR:satchel>"
    )
    if(TARGET qt6keychain)
        list(APPEND _satchel_runtime_directories "$<TARGET_FILE_DIR:qt6keychain>")
    endif()
    # CMP0207 (CMake 4.3+) normalizes Windows paths before regex matching;
    # without it every system32 dependency produces a policy warning.
    install(CODE [[
        if(POLICY CMP0207)
            cmake_policy(SET CMP0207 NEW)
        endif()
        # Keep the Windows package flat: satchel.exe, Qt DLLs, plugins and
        # non-Qt runtime DLLs all live directly under the install prefix.
        set(QT_DEPLOY_BIN_DIR ".")
        set(QT_DEPLOY_LIB_DIR ".")
        set(QT_DEPLOY_PLUGINS_DIR ".")
    ]])
    install(RUNTIME_DEPENDENCY_SET satchel_runtime
        PRE_EXCLUDE_REGEXES
            "api-ms-.*"
            "ext-ms-.*"
            "^[Qq][Tt]6.*"
        POST_EXCLUDE_REGEXES
            ".*[Ww]indows.*"
        DIRECTORIES
            ${_satchel_runtime_directories}
        RUNTIME DESTINATION .
    )

    qt_generate_deploy_qml_app_script(
        TARGET satchel
        OUTPUT_SCRIPT satchel_deploy_script
        NO_TRANSLATIONS
        # Only SQLite is used; skip other SQL drivers (qsqlpsql pulls in
        # LIBPQ.dll, which is not part of the Qt/vcpkg runtime).
        DEPLOY_TOOL_OPTIONS "--exclude-plugins=qsqlpsql,qsqlodbc,qsqlmimer,qsqloci,qsqlibase,qsqlds"
    )
    install(SCRIPT ${satchel_deploy_script})
    install(SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/cmake/VerifyRuntimeDependencies.cmake")
else()
    install(TARGETS satchel RUNTIME DESTINATION .)
endif()
include(cmake/DeveloperTools.cmake)

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests EXCLUDE_FROM_ALL)
endif()
