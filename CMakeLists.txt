cmake_minimum_required(VERSION 3.29)
project(Rdr2ModManager VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(ENABLE_ASAN "Build with AddressSanitizer" OFF)
if(ENABLE_ASAN)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$" OR MSVC)
        message(FATAL_ERROR "AddressSanitizer requires GCC or Clang with GNU-style options")
    endif()
    add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address)
endif()
find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2 Network Concurrent Xml)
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
    src/app/dependencies/PackageLayout.h
    src/app/dependencies/ArchiveExtractor.cpp
    src/app/dependencies/DependencyScanResult.cpp
    src/app/dependencies/DependencyScanResult.h
    src/app/dependencies/DependencyScanner.cpp
    src/app/dependencies/DependencyScanner.h
    src/app/dependencies/FileTransaction.cpp
    src/app/dependencies/OptiScalerReleaseDownloader.cpp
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
    src/app/ini/IniParser.cpp
    src/app/ini/IniParser.h
    src/app/mods/ModFileController.cpp
    src/app/mods/ModFileController.h
    src/app/nexus/NexusModsController.cpp
    src/app/nexus/NexusModsControllerDownload.cpp
    src/app/nexus/NexusModsControllerParsing.cpp
    src/app/nexus/NexusModsControllerVisualReview.cpp
    src/app/nexus/NexusModsController.h
    src/app/nexus/NexusSaveMetadata.h
    src/app/saves/SaveManagerController.cpp
    src/app/saves/SaveManagerController.h
)
qt_add_executable(rdr2-mod-manager ${APP_CPP_SOURCES})
target_compile_definitions(rdr2-mod-manager PRIVATE SATCHEL_VERSION="${PROJECT_VERSION}")
if(MSVC)
    target_compile_options(rdr2-mod-manager PRIVATE /W4 /we4996)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(rdr2-mod-manager PRIVATE
        -Wall -Wextra -Wpedantic -Werror=deprecated-declarations
    )
endif()
set_target_properties(rdr2-mod-manager PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/bin/$<0:>"
    WIN32_EXECUTABLE TRUE
)
file(GLOB_RECURSE THIRD_PARTY_LICENSES CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
    "assets/licenses/*.txt")
foreach(required_notice IN ITEMS
    assets/licenses/qt/LGPL-3.0-only.txt
    assets/licenses/qt/GPL-3.0-only.txt
    assets/licenses/libarchive/BSD-2-Clause.txt
    assets/licenses/libarchive/BSD-4-Clause-UC.txt
)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${required_notice}")
        message(FATAL_ERROR "Missing bundled license notice: ${required_notice}")
    endif()
endforeach()
qt_add_qml_module(rdr2-mod-manager
    URI Rdr2ModManager
    VERSION 1.0
    NO_IMPORT_SCAN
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
target_link_libraries(rdr2-mod-manager PRIVATE Qt6::Quick Qt6::QuickControls2 Qt6::Network Qt6::Concurrent Qt6::Xml LibArchive::LibArchive)
include(cmake/DeveloperTools.cmake)

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests EXCLUDE_FROM_ALL)
endif()
