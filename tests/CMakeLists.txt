find_package(Qt6 6.8 REQUIRED COMPONENTS Test Quick QuickControls2 QuickTest Sql)

# Test executables must stay console subsystem so CTest captures stdout/stderr
# on Windows even if a parent build sets CMAKE_WIN32_EXECUTABLE.
set(CMAKE_WIN32_EXECUTABLE OFF)

add_library(satchel-storage STATIC
    ../src/app/storage/AppDatabase.cpp
    ../src/app/storage/AppDatabase.h
    ../src/app/storage/KeychainSecretStore.cpp
    ../src/app/storage/KeychainSecretStore.h
    ../src/app/storage/LegacyIniMigration.cpp
    ../src/app/storage/LegacyIniMigration.h
    ../src/app/storage/SecretStore.h
    ../src/app/dependencies/DependencyScanStore.cpp
    ../src/app/dependencies/DependencyScanStore.h
    ../src/app/mods/ModCatalogStore.cpp
    ../src/app/mods/ModCatalogStore.h
    ../src/app/nexus/DownloadLibraryStore.cpp
    ../src/app/nexus/DownloadLibraryStore.h
)
target_link_libraries(satchel-storage PUBLIC Qt6::Sql Qt6Keychain::Qt6Keychain)
if(MSVC)
    target_compile_options(satchel-storage PRIVATE /W4 /we4996)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(satchel-storage PRIVATE
        -Wall -Wextra -Wpedantic -Werror=deprecated-declarations
    )
endif()

add_test(NAME lint-cpp-tests COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/LintCppTests.py")

qt_add_executable(ini-parser-tests
    IniParserTests.cpp
    ../src/app/ini/IniParser.cpp
    ../src/app/ini/IniParser.h
)
target_link_libraries(ini-parser-tests PRIVATE Qt6::Test)
target_compile_definitions(ini-parser-tests PRIVATE
    INI_TEST_FIXTURE="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/parser-coverage.ini"
    INI_TEST_DOT="${CMAKE_BINARY_DIR}/parser-coverage.ini.ast.dot"
)
add_test(NAME ini-parser-tests COMMAND ini-parser-tests)

qt_add_executable(file-transaction-tests
    FileTransactionTests.cpp
    ../src/app/dependencies/FileTransaction.cpp
    ../src/app/dependencies/FileTransaction.h
    ../src/app/dependencies/DependencyInstallPlan.h
)
target_link_libraries(file-transaction-tests PRIVATE Qt6::Test)
add_test(NAME file-transaction-tests COMMAND file-transaction-tests)

qt_add_executable(dependency-installer-tests
    DependencyInstallerTests.cpp
    ../src/app/dependencies/DependencyInstaller.cpp
    ../src/app/dependencies/DependencyInstaller.h
    ../src/app/dependencies/OptiScalerReleaseDownloader.cpp
    ../src/app/dependencies/OptiScalerReleaseDownloader.h
    ../src/app/dependencies/UltimateAsiLoaderDownloader.cpp
    ../src/app/dependencies/UltimateAsiLoaderDownloader.h
    ../src/app/dependencies/ArchiveExtractor.cpp
    ../src/app/dependencies/DependencyScanner.cpp
    ../src/app/dependencies/DependencyScanResult.cpp
    ../src/app/dependencies/FileTransaction.cpp
    ../src/app/dependencies/PackageLayout.cpp
)
target_link_libraries(dependency-installer-tests PRIVATE satchel-storage Qt6::Test Qt6::Network Qt6::Concurrent LibArchive::LibArchive)
add_test(NAME dependency-installer-tests COMMAND dependency-installer-tests)

qt_add_executable(dependency-controller-tests
    DependencyControllerTests.cpp
    ../src/app/dependencies/DependencyController.cpp
    ../src/app/dependencies/DependencyController.h
    ../src/app/dependencies/DependencyScanResult.cpp
    ../src/app/dependencies/DependencyScanResult.h
    ../src/app/dependencies/DependencyScanner.cpp
    ../src/app/dependencies/DependencyScanner.h
    ../src/app/game/GameLocator.cpp
    ../src/app/game/GameLocator.h
)
target_link_libraries(dependency-controller-tests PRIVATE satchel-storage Qt6::Test)
add_test(NAME dependency-controller-tests COMMAND dependency-controller-tests)

qt_add_executable(save-manager-tests
    SaveManagerTests.cpp
    ../src/app/saves/SaveManagerController.cpp
    ../src/app/saves/SaveManagerController.h
    ../src/app/dependencies/ArchiveExtractor.cpp
    ../src/app/dependencies/ArchiveExtractor.h
)
target_link_libraries(save-manager-tests PRIVATE Qt6::Test LibArchive::LibArchive)
add_test(NAME save-manager-tests COMMAND save-manager-tests)

qt_add_executable(app-settings-tests
    AppSettingsTests.cpp
    ../src/app/game/AppSettings.cpp
    ../src/app/game/AppSettings.h
)
target_link_libraries(app-settings-tests PRIVATE satchel-storage Qt6::Test)
add_test(NAME app-settings-tests COMMAND app-settings-tests)

qt_add_executable(storage-migration-tests
    StorageMigrationTests.cpp
)
target_link_libraries(storage-migration-tests PRIVATE satchel-storage Qt6::Test)
add_test(NAME storage-migration-tests COMMAND storage-migration-tests)

qt_add_executable(nexus-download-manager-tests
    NexusDownloadManagerTests.cpp
    ../src/app/dependencies/ArchiveExtractor.cpp
    ../src/app/dependencies/ArchiveExtractor.h
    ../src/app/nexus/NexusModsController.cpp
    ../src/app/nexus/NexusModsController.h
    ../src/app/nexus/NexusModsControllerDownload.cpp
    ../src/app/nexus/NexusModsControllerParsing.cpp
    ../src/app/nexus/NexusModsControllerVisualReview.cpp
    ../src/app/game/AppSettings.cpp
    ../src/app/game/AppSettings.h
)
target_link_libraries(nexus-download-manager-tests PRIVATE satchel-storage Qt6::Test Qt6::Network Qt6::Gui LibArchive::LibArchive)
add_test(NAME nexus-download-manager-tests COMMAND nexus-download-manager-tests)

qt_add_executable(mod-controller-tests
    ModControllerTests.cpp
    ../src/app/mods/ModController.cpp
    ../src/app/mods/ModController.h
    ../src/app/mods/ModDeletionService.cpp
    ../src/app/mods/ModDeletionService.h
    ../src/app/mods/ModPackageService.cpp
    ../src/app/mods/ModPackageService.h
    ../src/app/mods/PluginService.cpp
    ../src/app/mods/PluginService.h
    ../src/app/mods/FomodInstaller.cpp
    ../src/app/mods/FomodInstaller.h
    ../src/app/mods/ModScanner.cpp
    ../src/app/mods/LmlCatalog.cpp
    ../src/app/mods/LmlCatalog.h
    ../src/app/mods/ModScanner.h
    ../src/app/dependencies/ArchiveExtractor.cpp
    ../src/app/dependencies/ArchiveExtractor.h
    ../src/app/dependencies/FileTransaction.cpp
    ../src/app/dependencies/FileTransaction.h
    ../src/app/dependencies/DependencyInstallPlan.h
    ../src/app/game/GameLocator.cpp
    ../src/app/game/GameLocator.h
)
target_link_libraries(mod-controller-tests PRIVATE satchel-storage Qt6::Test Qt6::Concurrent Qt6::Xml LibArchive::LibArchive)
add_test(NAME mod-controller-tests COMMAND mod-controller-tests)

qt_add_executable(mod-file-controller-tests
    ModFileControllerTests.cpp
    ../src/app/mods/ModFileController.cpp
    ../src/app/mods/ModFileController.h
    ../src/app/ini/IniParser.cpp
    ../src/app/ini/IniParser.h
)
target_link_libraries(mod-file-controller-tests PRIVATE Qt6::Test Qt6::Gui Qt6::Concurrent)
add_test(NAME mod-file-controller-tests COMMAND mod-file-controller-tests)

qt_add_executable(conflict-analyzer-tests
    ConflictAnalyzerTests.cpp
    ../src/app/conflicts/ConflictAnalyzer.cpp
    ../src/app/conflicts/ConflictAnalyzer.h
    ../src/app/conflicts/ConflictScanTypes.h
)
target_link_libraries(conflict-analyzer-tests PRIVATE Qt6::Test)
add_test(NAME conflict-analyzer-tests COMMAND conflict-analyzer-tests)

qt_add_executable(conflict-scanner-tests
    ConflictScannerTests.cpp
    ../src/app/conflicts/ConflictScanner.cpp
    ../src/app/conflicts/ModDiscovery.cpp
    ../src/app/conflicts/LmlManifestParser.cpp
    ../src/app/conflicts/ResourceResolver.cpp
    ../src/app/conflicts/ConflictAnalyzer.cpp
    ../src/app/mods/LmlCatalog.cpp
)
target_link_libraries(conflict-scanner-tests PRIVATE Qt6::Test Qt6::Xml)
add_test(NAME conflict-scanner-tests COMMAND conflict-scanner-tests)

qt_add_executable(conflict-controller-tests
    ConflictControllerTests.cpp
    ../src/app/conflicts/ConflictController.cpp
    ../src/app/conflicts/ConflictController.h
    ../src/app/conflicts/ConflictScanner.cpp
    ../src/app/conflicts/ModDiscovery.cpp
    ../src/app/conflicts/LmlManifestParser.cpp
    ../src/app/conflicts/ResourceResolver.cpp
    ../src/app/conflicts/ConflictAnalyzer.cpp
    ../src/app/mods/LmlCatalog.cpp
    ../src/app/game/GameLocator.cpp
)
target_link_libraries(conflict-controller-tests PRIVATE Qt6::Test Qt6::Concurrent Qt6::Xml)
add_test(NAME conflict-controller-tests COMMAND conflict-controller-tests)

qt_add_executable(conflict-scanner-page-quick-tests
    ConflictScannerPageQuickTests.cpp
)
set_source_files_properties(
    "${CMAKE_SOURCE_DIR}/src/app/Theme.qml" PROPERTIES QT_RESOURCE_ALIAS Theme.qml
)
set_source_files_properties(
    "${CMAKE_SOURCE_DIR}/src/app/components/ActionButton.qml" PROPERTIES QT_RESOURCE_ALIAS ActionButton.qml
)
set_source_files_properties(
    "${CMAKE_SOURCE_DIR}/src/app/components/Caption.qml" PROPERTIES QT_RESOURCE_ALIAS Caption.qml
)
set_source_files_properties(
    "${CMAKE_SOURCE_DIR}/src/app/pages/ConflictScannerPage.qml" PROPERTIES QT_RESOURCE_ALIAS ConflictScannerPage.qml
)
set_source_files_properties(
    "${CMAKE_SOURCE_DIR}/src/app/pages/conflicts/components/ConflictFindingRow.qml"
    PROPERTIES QT_RESOURCE_ALIAS ConflictFindingRow.qml
)
set_source_files_properties(
    "${CMAKE_SOURCE_DIR}/src/app/pages/conflicts/components/ConflictFindingDetail.qml"
    PROPERTIES QT_RESOURCE_ALIAS ConflictFindingDetail.qml
)
set_source_files_properties(
    "${CMAKE_SOURCE_DIR}/src/app/pages/conflicts/components/ConflictWarningList.qml"
    PROPERTIES QT_RESOURCE_ALIAS ConflictWarningList.qml
)
set_source_files_properties(
    "${CMAKE_SOURCE_DIR}/src/app/components/Rule.qml" PROPERTIES QT_RESOURCE_ALIAS Rule.qml
)
set_source_files_properties(
    "${CMAKE_SOURCE_DIR}/src/app/components/Tag.qml" PROPERTIES QT_RESOURCE_ALIAS Tag.qml
)
set_source_files_properties(
    "${CMAKE_SOURCE_DIR}/src/app/pages/inventory/components/PresetList.qml" PROPERTIES QT_RESOURCE_ALIAS PresetList.qml
)
qt_add_qml_module(conflict-scanner-page-quick-tests
    URI Satchel
    VERSION 1.0
    NO_CACHEGEN
    NO_IMPORT_SCAN
    QML_FILES
        "${CMAKE_SOURCE_DIR}/src/app/Theme.qml"
        "${CMAKE_SOURCE_DIR}/src/app/components/ActionButton.qml"
        "${CMAKE_SOURCE_DIR}/src/app/components/Caption.qml"
        "${CMAKE_SOURCE_DIR}/src/app/components/Rule.qml"
        "${CMAKE_SOURCE_DIR}/src/app/components/Tag.qml"
        "${CMAKE_SOURCE_DIR}/src/app/pages/ConflictScannerPage.qml"
        "${CMAKE_SOURCE_DIR}/src/app/pages/conflicts/components/ConflictFindingRow.qml"
        "${CMAKE_SOURCE_DIR}/src/app/pages/conflicts/components/ConflictFindingDetail.qml"
        "${CMAKE_SOURCE_DIR}/src/app/pages/conflicts/components/ConflictWarningList.qml"
        "${CMAKE_SOURCE_DIR}/src/app/pages/inventory/components/PresetList.qml"
)
target_link_libraries(conflict-scanner-page-quick-tests PRIVATE Qt6::Quick Qt6::QuickControls2 Qt6::QuickTest)
target_compile_definitions(conflict-scanner-page-quick-tests PRIVATE
    QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/qml"
)
add_test(NAME conflict-scanner-page-quick-tests COMMAND conflict-scanner-page-quick-tests)
set_tests_properties(conflict-scanner-page-quick-tests PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
)

qt_add_executable(exception-reporter-tests
    ExceptionReporterTests.cpp
    ../src/app/diagnostics/Collectors.cpp
    ../src/app/diagnostics/ScriptHookTraceParser.cpp
    ../src/app/diagnostics/DiagnosticCorrelator.cpp
    ../src/app/diagnostics/DiagnosticReportJson.cpp
    ../src/app/diagnostics/ExceptionReporter.cpp
    ../src/app/conflicts/ConflictScanner.cpp
    ../src/app/conflicts/ModDiscovery.cpp
    ../src/app/conflicts/LmlManifestParser.cpp
    ../src/app/conflicts/ResourceResolver.cpp
    ../src/app/conflicts/ConflictAnalyzer.cpp
    ../src/app/mods/LmlCatalog.cpp
)
target_link_libraries(exception-reporter-tests PRIVATE Qt6::Test Qt6::Xml)
add_test(NAME exception-reporter-tests COMMAND exception-reporter-tests)

qt_add_executable(exception-reporter-controller-tests
    ExceptionReporterControllerTests.cpp
    ../src/app/diagnostics/ExceptionReporterController.cpp
    ../src/app/diagnostics/ExceptionReporterController.h
    ../src/app/diagnostics/Collectors.cpp
    ../src/app/diagnostics/ScriptHookTraceParser.cpp
    ../src/app/diagnostics/DiagnosticCorrelator.cpp
    ../src/app/diagnostics/DiagnosticReportJson.cpp
    ../src/app/diagnostics/ExceptionReporter.cpp
    ../src/app/conflicts/ConflictScanner.cpp
    ../src/app/conflicts/ModDiscovery.cpp
    ../src/app/conflicts/LmlManifestParser.cpp
    ../src/app/conflicts/ResourceResolver.cpp
    ../src/app/conflicts/ConflictAnalyzer.cpp
    ../src/app/mods/LmlCatalog.cpp
)
target_link_libraries(exception-reporter-controller-tests PRIVATE Qt6::Test Qt6::Concurrent Qt6::Xml)
add_test(NAME exception-reporter-controller-tests COMMAND exception-reporter-controller-tests)

if(WIN32)
    if(TARGET qt6keychain)
        set(_satchel_qtkeychain_test_target qt6keychain)
    elseif(TARGET Qt6Keychain::Qt6Keychain)
        set(_satchel_qtkeychain_test_target Qt6Keychain::Qt6Keychain)
    endif()
    if(_satchel_qtkeychain_test_target)
        # QtKeychain is not deployed by vcpkg or windeployqt. Test executables
        # link it through satchel-storage and need it beside them on Windows.
        get_directory_property(_satchel_test_targets BUILDSYSTEM_TARGETS)
        foreach(_satchel_test_target IN LISTS _satchel_test_targets)
            get_target_property(_satchel_test_type ${_satchel_test_target} TYPE)
            if(_satchel_test_type STREQUAL "EXECUTABLE")
                add_custom_command(TARGET ${_satchel_test_target} POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "$<TARGET_FILE:${_satchel_qtkeychain_test_target}>"
                        "$<TARGET_FILE_DIR:${_satchel_test_target}>"
                    VERBATIM)
            endif()
        endforeach()
    endif()
endif()
