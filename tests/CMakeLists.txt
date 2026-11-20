find_package(Qt6 6.8 REQUIRED COMPONENTS Test)

add_test(NAME lint-cpp-tests COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/LintCppTests.py")

qt_add_executable(ini-parser-tests
    IniParserTests.cpp
    ../src/app/ini/IniParser.cpp
    ../src/app/ini/IniParser.h
)
target_link_libraries(ini-parser-tests PRIVATE Qt6::Test)
target_compile_definitions(ini-parser-tests PRIVATE
    INI_TEST_FIXTURE="${CMAKE_SOURCE_DIR}/test_example.ini"
    INI_TEST_DOT="${CMAKE_BINARY_DIR}/test_example.ini.ast.dot"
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
    ../src/app/dependencies/ArchiveExtractor.cpp
    ../src/app/dependencies/FileTransaction.cpp
    ../src/app/dependencies/PackageLayout.cpp
)
target_link_libraries(dependency-installer-tests PRIVATE Qt6::Test Qt6::Network Qt6::Concurrent LibArchive::LibArchive)
add_test(NAME dependency-installer-tests COMMAND dependency-installer-tests)

qt_add_executable(dependency-controller-tests
    DependencyControllerTests.cpp
    ../src/app/dependencies/DependencyController.cpp
    ../src/app/dependencies/DependencyController.h
    ../src/app/dependencies/DependencyScanStore.cpp
    ../src/app/dependencies/DependencyScanStore.h
    ../src/app/dependencies/DependencyScanResult.cpp
    ../src/app/dependencies/DependencyScanResult.h
    ../src/app/dependencies/DependencyScanner.cpp
    ../src/app/dependencies/DependencyScanner.h
    ../src/app/game/GameLocator.cpp
    ../src/app/game/GameLocator.h
)
target_link_libraries(dependency-controller-tests PRIVATE Qt6::Test)
add_test(NAME dependency-controller-tests COMMAND dependency-controller-tests)

qt_add_executable(mod-controller-tests
    ModControllerTests.cpp
    ../src/app/mods/ModController.cpp
    ../src/app/mods/ModController.h
    ../src/app/mods/ModCatalogStore.cpp
    ../src/app/mods/ModCatalogStore.h
    ../src/app/mods/ModDeletionService.cpp
    ../src/app/mods/ModDeletionService.h
    ../src/app/mods/ModPackageService.cpp
    ../src/app/mods/ModPackageService.h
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
target_link_libraries(mod-controller-tests PRIVATE Qt6::Test Qt6::Concurrent Qt6::Xml LibArchive::LibArchive)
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
