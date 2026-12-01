#include "diagnostics/DiagnosticMain.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <cstdio>

#include "browse/BrowseController.h"
#include "conflicts/ConflictController.h"
#include "conflicts/ConflictScanMain.h"
#include "dependencies/DependencyController.h"
#include "dependencies/DependencyInstaller.h"
#include "diagnostics/ExceptionReporterController.h"
#include "game/GameLaunchController.h"
#include "game/GameSetup.h"
#include "mods/ModController.h"
#include "mods/ModFileController.h"
#include "nexus/NexusModsController.h"

int main(int argc, char* argv[]) {
    if (argc > 1 && QByteArray(argv[1]) == "--diagnostic-report")
        return runDiagnosticReport(argc, argv);
    if (argc > 1 && QByteArray(argv[1]) == "--scan-conflicts")
        return runConflictScan(argc, argv);
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName("Satchel");
    QCoreApplication::setApplicationVersion(QStringLiteral(SATCHEL_VERSION));
    app.setWindowIcon(QIcon(":/qt/qml/Rdr2ModManager/assets/icon.png"));
    QQuickStyle::setStyle("Basic");
    QFontDatabase::addApplicationFont(
        ":/qt/qml/Rdr2ModManager/assets/fonts/FiraSansCondensed-Bold.ttf");
    GameSetup gameSetup;
    DependencyInstaller dependencyInstaller;
    dependencyInstaller.setSettingsFilePath(gameSetup.settingsFilePath());
    DependencyController dependencyController(gameSetup.settingsFilePath());
    ModController modController(gameSetup.settingsFilePath());
    GameLaunchController gameLaunchController;
    gameLaunchController.setSettingsFilePath(gameSetup.settingsFilePath());
    ModFileController modFileController;
    BrowseController browseController;
    NexusModsController nexusModsController;
    ConflictController conflictController;
    diagnostics::ExceptionReporterController exceptionReporterController;
    QQmlApplicationEngine engine;
    QFile satchelLicense(":/qt/qml/Rdr2ModManager/LICENSE");
    const QString satchelLicenseText = satchelLicense.open(QIODevice::ReadOnly)
                                           ? QString::fromUtf8(satchelLicense.readAll())
                                           : QStringLiteral("License text could not be loaded.");
    engine.rootContext()->setContextProperty("satchelLicenseText", satchelLicenseText);
    QFile fontLicense(":/qt/qml/Rdr2ModManager/assets/fonts/OFL.txt");
    const QString fontLicenseText = fontLicense.open(QIODevice::ReadOnly)
                                        ? QString::fromUtf8(fontLicense.readAll())
                                        : QStringLiteral("License text could not be loaded.");
    engine.rootContext()->setContextProperty("fontLicenseText", fontLicenseText);
    QVariantList licenseNotices;
    QDirIterator licenseFiles(":/qt/qml/Rdr2ModManager/assets/licenses", {"*.txt"}, QDir::Files,
                              QDirIterator::Subdirectories);
    while (licenseFiles.hasNext()) {
        const QString path = licenseFiles.next();
        QFile file(path);
        if (file.open(QIODevice::ReadOnly)) {
            const QFileInfo info(file);
            licenseNotices.append(QVariantMap{{"component", info.dir().dirName()},
                                              {"name", info.completeBaseName()},
                                              {"text", QString::fromUtf8(file.readAll())}});
        }
    }
    engine.rootContext()->setContextProperty("licenseNotices", licenseNotices);
    engine.rootContext()->setContextProperty("dependencyInstaller", &dependencyInstaller);
    engine.rootContext()->setContextProperty("gameSetup", &gameSetup);
    engine.rootContext()->setContextProperty("gameLaunchController", &gameLaunchController);
    engine.rootContext()->setContextProperty("dependencyController", &dependencyController);
    engine.rootContext()->setContextProperty("modController", &modController);
    engine.rootContext()->setContextProperty("modFileController", &modFileController);
    engine.rootContext()->setContextProperty("browseController", &browseController);
    engine.rootContext()->setContextProperty("nexusModsController", &nexusModsController);
    engine.rootContext()->setContextProperty("conflictController", &conflictController);
    engine.rootContext()->setContextProperty("exceptionReporterController",
                                             &exceptionReporterController);
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Rdr2ModManager", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;

    // Optional visual-review captures; all state belongs to the sample-data shell.
    const QStringList args = app.arguments();
    const auto captureIndex = args.indexOf("--capture");
    if (captureIndex >= 0 && captureIndex + 1 < args.size()) {
        const QString& directory = args.at(captureIndex + 1);
        nexusModsController.showVisualReviewSample();
        QDir().mkpath(directory);
        // Capture-only, fictional results; this object never scans or writes game files.
        QQmlComponent previewComponent(&engine);
        previewComponent.setData(R"(
            import QtQml
            QtObject {
                property var result: ({ findings: [], warnings: [], sourceCount: 0, claimCount: 0 })
                property bool hasResult: true
                property bool scanning: false
                property string error: ""
                function scanAsync() {}
            }
        )",
                                 QUrl());
        QObject* previewController = previewComponent.create();
        if (previewController) {
            previewController->setParent(&engine);
            QVariantList previewFindings{
                QVariantMap{
                    {"category", "EVIDENCE_ASSOCIATION"},
                    {"description",
                     "Sample: two mods replace the same resource with different files."},
                    {"resourceId", "update:/common/data/horse.meta"},
                    {"sourceModIds", QStringList{"Sample Ranch Effects", "Sample Stable Pack"}},
                    {"evidencePaths", QStringList{"lml/Sample Ranch Effects/install.xml",
                                                  "lml/Sample Stable Pack/horse.meta"}},
                    {"expectedWinner", ""}},
                QVariantMap{
                    {"category", "IDENTICAL_DUPLICATE"},
                    {"description", "Sample: two mods supply the same file contents."},
                    {"resourceId", "update:/common/data/camp.meta"},
                    {"sourceModIds", QStringList{"Sample Ranch Effects", "Sample Camp Pack"}},
                    {"evidencePaths", QStringList{"lml/Sample Camp Pack/install.xml"}},
                    {"expectedWinner", ""}}};
            QVariantList previewWarnings{
                QVariantMap{{"category", "UNRESOLVED_RESOURCE"},
                            {"message", "Sample: the target could not be identified; this is not a "
                                        "confirmed conflict."},
                            {"path", "lml/stream/sample.ytd"},
                            {"line", 0},
                            {"sources", QStringList{"LML stream folder"}},
                            {"evidencePaths", QStringList{"lml/stream/sample.ytd"}}},
                QVariantMap{
                    {"category", "MISSING_RESOURCE"},
                    {"message",
                     "Sample: a referenced file was not found; review whether it is needed."},
                    {"path", "lml/Sample Ranch Effects/optional/file.meta"},
                    {"line", 12},
                    {"sources", QStringList{"Sample Ranch Effects"}},
                    {"evidencePaths", QStringList{"lml/Sample Ranch Effects/install.xml"}}}};
            previewController->setProperty("result", QVariantMap{{"findings", previewFindings},
                                                                 {"warnings", previewWarnings},
                                                                 {"sourceCount", 4},
                                                                 {"claimCount", 12}});
            if (QObject* scannerPage =
                    engine.rootObjects().first()->findChild<QObject*>("conflictScannerPage")) {
                scannerPage->setProperty("controller", QVariant::fromValue(previewController));
                QMetaObject::invokeMethod(scannerPage, "rebuildFilteredFindings");
            }
        }
        QQmlComponent reporterPreviewComponent(&engine);
        reporterPreviewComponent.setData(R"(
            import QtQml
            QtObject {
                property var result: ({})
                property bool hasResult: true
                property bool collecting: false
                property string status: "Sample report · fictional visual preview"
                property string error: ""
                property var lmlLogPaths: []
                property var protonLogPaths: []
                property var protonCrashFilePaths: []
                property var crashFilePaths: []
                function collectAsync() {}
                function exportJson(path) { return true }
            }
        )",
                                         QUrl());
        QObject* reporterPreviewController = reporterPreviewComponent.create();
        if (reporterPreviewController) {
            reporterPreviewController->setParent(&engine);
            reporterPreviewController->setProperty(
                "result",
                QVariantMap{
                    {"reportId", "sample-report-001"},
                    {"generatedAt", "Sample timestamp"},
                    {"platform", "Sample Linux / Proton"},
                    {"artifacts",
                     QVariantList{QVariantMap{{"path", "Sample: lml/Sample Mod/ScriptHook.log"},
                                              {"type", "LML log"}},
                                  QVariantMap{{"path", "Sample: crash/sample.dmp"},
                                              {"type", "Crash dump"}}}},
                    {"events", QVariantList{QVariantMap{{"category", "Sample log event"}}}},
                    {"traceExcerpts",
                     QVariantList{QVariantMap{
                         {"source", "ScriptHookRDR2.log"},
                         {"firstLine", 1},
                         {"text", "[16:09:02] Exception Caught\n"
                                  "[16:09:02] Faulting Fiber: ExampleMod.asi\n"
                                  "[16:09:02] Exception Type: STATUS_ACCESS_VIOLATION\n"
                                  "[16:09:02] [Error] [SCRIPT] ExampleMod.asi caused an error!"}}}},
                    {"conflictFindings", QVariantList{}},
                    {"runtimeFindings",
                     QVariantList{QVariantMap{
                         {"id", "sample-finding-1"},
                         {"title", "Sample: ScriptHook reported an error in ExampleMod.asi"},
                         {"category", "SCRIPT_HOOK_MOD_ERROR"},
                         {"severity", "error"},
                         {"evidenceStrength", "direct log evidence"},
                         {"description",
                          "Sample: ScriptHook recorded STATUS_ACCESS_VIOLATION in a fictional "
                          "mod. This sample does not describe the selected game."},
                         {"evidenceExcerpt",
                          "[16:09:02] Exception Caught\n"
                          "[16:09:02] Faulting Fiber: ExampleMod.asi\n"
                          "[16:09:02] Exception Type: STATUS_ACCESS_VIOLATION\n"
                          "[16:09:02] [Error] [SCRIPT] ExampleMod.asi caused an error!"},
                         {"affectedMods", QStringList{"Sample: asi:ExampleMod.asi"}},
                         {"affectedResources", QStringList{}},
                         {"evidenceIds", QStringList{"ScriptHookRDR2.log:sample lines 1-4"}},
                         {"expectedWinner", ""},
                         {"action", "Review both mods and the source files."}}}},
                    {"warnings",
                     QVariantList{QVariantMap{
                         {"category", "COLLECTION_NOTE"},
                         {"message",
                          "This sample is fictional and does not describe the selected game."}}}},
                    {"suggestedActions", QStringList{"Review included evidence before sharing."}}});
            if (QObject* reporterPage =
                    engine.rootObjects().first()->findChild<QObject*>("exceptionReporterPage"))
                reporterPage->setProperty("controller",
                                          QVariant::fromValue(reporterPreviewController));
        }
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        window->setProperty("gamePath", QStringLiteral("Sample game folder · visual preview"));
        window->setProperty("gameFolderSelected", false);
        window->setProperty("detectedGamePath", QString());
        window->setProperty("setupPath", QString());
        window->setProperty("setupError", QString());
        window->resize(1440, 900);
        QTimer::singleShot(700, &app, [window, directory] {
            window->grabWindow().save(directory + "/setup.png");
            window->setProperty("gameFolderSelected", true);
        });
        QTimer::singleShot(900, &app, [window, directory] {
            window->grabWindow().save(directory + "/desktop.png");
            window->setProperty("activeTab", 2);
        });
        QTimer::singleShot(1000, &app, [window, directory, &app] {
            QObject* runSplitButton = window->findChild<QObject*>("runSplitButton");
            if (!runSplitButton || !QMetaObject::invokeMethod(runSplitButton, "openMenu"))
                return;
            QTimer::singleShot(160, &app, [window, directory, runSplitButton] {
                window->grabWindow().save(directory + "/run-options.png");
                QMetaObject::invokeMethod(runSplitButton, "closeMenu");
            });
        });
        QTimer::singleShot(1200, &app, [window, directory, &app] {
            QObject* runConfiguration = window->findChild<QObject*>("runConfigurationDialog");
            if (!runConfiguration ||
                !QMetaObject::invokeMethod(
                    runConfiguration, "openForGame",
                    Q_ARG(QVariant,
                          QVariant(QStringLiteral("Sample game folder · visual preview")))))
                return;
            QTimer::singleShot(180, &app, [window, directory, &app] {
                window->grabWindow().save(directory + "/run-configuration.png");
                if (QObject* advanced = window->findChild<QObject*>("advancedRunSettings"))
                    advanced->setProperty("checked", true);
                window->resize(760, 620);
                QTimer::singleShot(180, &app, [window, directory] {
                    window->grabWindow().save(directory + "/run-configuration-compact.png");
                    if (QObject* dialog = window->findChild<QObject*>("runConfigurationWindow"))
                        QMetaObject::invokeMethod(dialog, "close");
                    window->resize(1440, 900);
                });
            });
        });
        QTimer::singleShot(1600, &app, [window, directory] {
            window->grabWindow().save(directory + "/logs.png");
            window->setProperty("page", 1);
        });
        QTimer::singleShot(1900, &app, [window, directory] {
            window->grabWindow().save(directory + "/dependencies.png");
            window->setProperty("page", 0);
            window->setProperty("activeTab", 0);
        });
        QTimer::singleShot(2050, &app, [window] { window->setProperty("page", 5); });
        QTimer::singleShot(2200, &app, [window, directory, &nexusModsController] {
            window->grabWindow().save(directory + "/discovery.png");
            nexusModsController.showVisualReviewSearchSample();
            if (QObject* discoveryPage = window->findChild<QObject*>("discoveryPage"))
                discoveryPage->setProperty("searchText", QStringLiteral("horse"));
        });
        QTimer::singleShot(2380, &app, [window, directory, &nexusModsController] {
            window->grabWindow().save(directory + "/discovery-search.png");
            nexusModsController.showVisualReviewErrorSample();
        });
        QTimer::singleShot(2560, &app, [window, directory, &nexusModsController] {
            window->grabWindow().save(directory + "/discovery-error.png");
            nexusModsController.showVisualReviewDetailSample();
        });
        QTimer::singleShot(2740, &app, [window, directory] {
            window->grabWindow().save(directory + "/discovery-detail.png");
            window->resize(760, 620);
        });
        QTimer::singleShot(2920, &app, [window, directory, &nexusModsController] {
            window->grabWindow().save(directory + "/discovery-detail-compact.png");
            nexusModsController.closeModDetails();
            nexusModsController.showVisualReviewSample();
            if (QObject* discoveryPage = window->findChild<QObject*>("discoveryPage"))
                discoveryPage->setProperty("searchText", QString{});
            window->resize(760, 620);
        });
        QTimer::singleShot(3100, &app, [window, directory] {
            window->grabWindow().save(directory + "/discovery-compact.png");
            window->resize(1440, 900);
            window->setProperty("page", 0);
        });
        QTimer::singleShot(3300, &app, [window, directory] {
            window->grabWindow().save(directory + "/overview.png");
            window->setProperty("activeTab", 1);
            window->resize(900, 740);
            window->setProperty("compactDetail", true);
        });
        QTimer::singleShot(3800, &app, [window, directory] {
            window->grabWindow().save(directory + "/compact.png");
            window->setProperty("compactDetail", false);
            window->setProperty("searchQuery", QStringLiteral("nothing-matches"));
        });
        QTimer::singleShot(4300, &app, [window, directory] {
            window->grabWindow().save(directory + "/empty.png");
            window->resize(1440, 900);
            window->setProperty("page", 2);
        });
        QTimer::singleShot(4800, &app, [window, directory] {
            window->grabWindow().save(directory + "/about.png");
            window->resize(760, 620);
        });
        QTimer::
            singleShot(5000, &app,
                       [window, directory, &app] {
                           const bool saved =
                               window->grabWindow().save(directory + "/about-compact.png");
                           window->setProperty("page", 0);
                           window->setProperty("searchQuery", QString{});
                           window->resize(1440, 900);
                           const QStringList files{"RanchEffects.asi",
                                                   "docs/README.md",
                                                   "docs/install-notes.txt",
                                                   "lml/Ranch Effects/install.xml",
                                                   "lml/Ranch Effects/stream/horsecoat.ytd",
                                                   "settings.ini",
                                                   "session.log"};
                           const QStringList included{"RanchEffects.asi",
                                                      "lml/Ranch Effects/install.xml",
                                                      "lml/Ranch Effects/stream/horsecoat.ytd",
                                                      "settings.ini", "session.log"};
                           QVariantList resultFiles;
                           for (const QString& file : files)
                               resultFiles.append(
                                   QVariantMap{{"sourcePath", file}, {"path", file}});
                           if (QObject* packageImport =
                                   window->findChild<QObject*>("packageImport")) {
                               QVariantList conflicts;
                               for (int index = 0; index < 12; ++index)
                                   conflicts.append(
                                       QStringLiteral("lml/Existing Mod/files/replaced-file-%1.dat")
                                           .arg(index + 1));
                               packageImport->setProperty(
                                   "packagePreview",
                                   QVariantMap{{"suggestedTarget", "MIXED"},
                                               {"conflicts", conflicts},
                                               {"lmlFolders", QStringList{"Base", "Extras"}},
                                               {"mixedLayout", true},
                                               {"files", files},
                                               {"sourceFiles", files},
                                               {"includedFiles", included},
                                               {"includedCount", included.size()},
                                               {"resultFiles", resultFiles},
                                               {"count", files.size()},
                                               {"error", QString{}}});
                               packageImport->setProperty("packagePath",
                                                          QStringLiteral("sample-package.zip"));
                               packageImport->setProperty("packageName",
                                                          QStringLiteral("Sample package"));
                               packageImport->setProperty("packageTarget", QStringLiteral("MIXED"));
                               packageImport->setProperty("packageDialogMode",
                                                          QStringLiteral("preview"));
                           }
                           QTimer::singleShot(500, &app,
                                              [window, directory, &app, saved, files, included] {
                                                  const bool treeSaved = window->grabWindow().save(
                                                      directory + "/package-tree.png");
                                                  if (QObject* browser =
                                                          window->findChild<QObject*>(
                                                              "browseModule")) {
                                                      browser->setProperty("files", files);
                                                      browser->setProperty("includedFiles",
                                                                           included);
                                                      browser->setProperty(
                                                          "mode", QStringLiteral("package"));
                                                      browser->setProperty(
                                                          "selectedPath",
                                                          QStringLiteral("docs/README.md"));
                                                      browser->setProperty(
                                                          "selectedText",
                                                          QStringLiteral(
                                                              "# Ranch Effects\n\nCopy the lml "
                                                              "folder into the game "
                                                              "directory.\n\nFor the optional ASI "
                                                              "plugin, keep "
                                                              "RanchEffects.asi beside RDR2.exe."));
                                                      browser->setProperty("textLoaded", true);
                                                      browser->setProperty("textError", QString{});
                                                  }
                                                  QTimer::singleShot(500, &app,
                                                                     [window, directory, &app,
                                                                      saved, treeSaved] {
                                                                         const bool sourceSaved =
                                                                             window->grabWindow()
                                                                                 .save(
                                                                                     directory +
                                                                                     "/package-"
                                                                                     "source.png");
                                                                         if (QObject* browser =
                                                                                 window->findChild<
                                                                                     QObject*>(
                                                                                     "browseModul"
                                                                                     "e")) {
                                                                             browser->setProperty(
                                                                                 "allowFolderSelect"
                                                                                 "ion",
                                                                                 true);
                                                                             browser->setProperty(
                                                                                 "selectedFolderPat"
                                                                                 "h",
                                                                                 QStringLiteral(
                                                                                     "lml/Ranch "
                                                                                     "Effects"));
                                                                             browser->setProperty(
                                                                                 "mode",
                                                                                 QStringLiteral(
                                                                                     "package"));
                                                                         }
                                                                         QTimer::singleShot(500,
                                                                                            &app, [window, directory, &app, saved, treeSaved, sourceSaved] {
                                                                                                const bool folderSaved =
                                                                                                    window
                                                                                                        ->grabWindow()
                                                                                                        .save(
                                                                                                            directory +
                                                                                                            "/package-folder-picker.png");
                                                                                                if (QObject* browser =
                                                                                                        window
                                                                                                            ->findChild<
                                                                                                                QObject*>(
                                                                                                                "browseModule")) {
                                                                                                    browser
                                                                                                        ->setProperty(
                                                                                                            "allowFolderSelection",
                                                                                                            false);
                                                                                                    browser
                                                                                                        ->setProperty(
                                                                                                            "selectedPath",
                                                                                                            QString{});
                                                                                                    browser
                                                                                                        ->setProperty(
                                                                                                            "selectedText",
                                                                                                            QString{});
                                                                                                    browser
                                                                                                        ->setProperty(
                                                                                                            "textLoaded",
                                                                                                            false);
                                                                                                    browser
                                                                                                        ->setProperty(
                                                                                                            "mode",
                                                                                                            QStringLiteral(
                                                                                                                "filesystem"));
                                                                                                    browser
                                                                                                        ->setProperty(
                                                                                                            "currentPath",
                                                                                                            QDir::
                                                                                                                currentPath());
                                                                                                }
                                                                                                QTimer::
                                                                                                    singleShot(500,
                                                                                                               &app,
                                                                                                               [window,
                                                                                                                directory,
                                                                                                                &app,
                                                                                                                saved,
                                                                                                                treeSaved,
                                                                                                                sourceSaved,
                                                                                                                folderSaved] {
                                                                                                                   const bool browseSaved =
                                                                                                                       window
                                                                                                                           ->grabWindow()
                                                                                                                           .save(
                                                                                                                               directory +
                                                                                                                               "/browse-filesystem.png");
                                                                                                                   if (QObject* browser =
                                                                                                                           window
                                                                                                                               ->findChild<
                                                                                                                                   QObject*>(
                                                                                                                                   "browseModule"))
                                                                                                                       browser
                                                                                                                           ->setProperty(
                                                                                                                               "mode",
                                                                                                                               QString{});
                                                                                                                   window
                                                                                                                       ->resize(
                                                                                                                           760,
                                                                                                                           620);
                                                                                                                   QTimer::singleShot(500,
                                                                                                                                      &app,
                                                                                                                                      [window, directory, &app, saved, treeSaved, sourceSaved, folderSaved, browseSaved] {
                                                                                                                                          const bool compactSaved =
                                                                                                                                              window
                                                                                                                                                  ->grabWindow()
                                                                                                                                                  .save(
                                                                                                                                                      directory +
                                                                                                                                                      "/package-tree-compact."
                                                                                                                                                      "png");
                                                                                                                                          window
                                                                                                                                              ->setProperty(
                                                                                                                                                  "page",
                                                                                                                                                  3);
                                                                                                                                          window
                                                                                                                                              ->resize(
                                                                                                                                                  1440,
                                                                                                                                                  900);
                                                                                                                                          QTimer::
                                                                                                                                              singleShot(
                                                                                                                                                  500,
                                                                                                                                                  &app,
                                                                                                                                                  [window,
                                                                                                                                                   directory,
                                                                                                                                                   &app,
                                                                                                                                                   saved,
                                                                                                                                                   treeSaved,
                                                                                                                                                   sourceSaved,
                                                                                                                                                   folderSaved,
                                                                                                                                                   browseSaved,
                                                                                                                                                   compactSaved] {
                                                                                                                                                      const bool scannerSaved =
                                                                                                                                                          window
                                                                                                                                                              ->grabWindow()
                                                                                                                                                              .save(
                                                                                                                                                                  directory +
                                                                                                                                                                  "/"
                                                                                                                                                                  "c"
                                                                                                                                                                  "o"
                                                                                                                                                                  "n"
                                                                                                                                                                  "f"
                                                                                                                                                                  "l"
                                                                                                                                                                  "i"
                                                                                                                                                                  "c"
                                                                                                                                                                  "t"
                                                                                                                                                                  "-"
                                                                                                                                                                  "s"
                                                                                                                                                                  "c"
                                                                                                                                                                  "a"
                                                                                                                                                                  "n"
                                                                                                                                                                  "n"
                                                                                                                                                                  "e"
                                                                                                                                                                  "r"
                                                                                                                                                                  "."
                                                                                                                                                                  "p"
                                                                                                                                                                  "n"
                                                                                                                                                                  "g");
                                                                                                                                                      window
                                                                                                                                                          ->resize(
                                                                                                                                                              760,
                                                                                                                                                              620);
                                                                                                                                                      QTimer::singleShot(500,
                                                                                                                                                                         &app,
                                                                                                                                                                         [window,
                                                                                                                                                                          directory,
                                                                                                                                                                          &app,
                                                                                                                                                                          saved,
                                                                                                                                                                          treeSaved,
                                                                                                                                                                          sourceSaved,
                                                                                                                                                                          folderSaved,
                                                                                                                                                                          browseSaved,
                                                                                                                                                                          compactSaved,
                                                                                                                                                                          scannerSaved] {
                                                                                                                                                                             const bool scannerCompactSaved =
                                                                                                                                                                                 window
                                                                                                                                                                                     ->grabWindow()
                                                                                                                                                                                     .save(
                                                                                                                                                                                         directory +
                                                                                                                                                                                         "/conflict-scanner-"
                                                                                                                                                                                         "compact.png");
                                                                                                                                                                             if (QObject* scannerPage =
                                                                                                                                                                                     window
                                                                                                                                                                                         ->findChild<
                                                                                                                                                                                             QObject*>(
                                                                                                                                                                                             "conflictScannerPage"))
                                                                                                                                                                                 scannerPage
                                                                                                                                                                                     ->setProperty(
                                                                                                                                                                                         "compactDetail",
                                                                                                                                                                                         true);
                                                                                                                                                                             QTimer::singleShot(
                                                                                                                                                                                 500,
                                                                                                                                                                                 &app,
                                                                                                                                                                                 [window,
                                                                                                                                                                                  directory,
                                                                                                                                                                                  &app,
                                                                                                                                                                                  saved,
                                                                                                                                                                                  treeSaved,
                                                                                                                                                                                  sourceSaved,
                                                                                                                                                                                  folderSaved,
                                                                                                                                                                                  browseSaved,
                                                                                                                                                                                  compactSaved,
                                                                                                                                                                                  scannerSaved,
                                                                                                                                                                                  scannerCompactSaved] {
                                                                                                                                                                                     const bool detailSaved =
                                                                                                                                                                                         window
                                                                                                                                                                                             ->grabWindow()
                                                                                                                                                                                             .save(
                                                                                                                                                                                                 directory +
                                                                                                                                                                                                 "/conflict-scanner-"
                                                                                                                                                                                                 "detail-compact.png");
                                                                                                                                                                                     window
                                                                                                                                                                                         ->setProperty(
                                                                                                                                                                                             "page",
                                                                                                                                                                                             4);
                                                                                                                                                                                     window
                                                                                                                                                                                         ->resize(
                                                                                                                                                                                             1440,
                                                                                                                                                                                             900);
                                                                                                                                                                                     QTimer::singleShot(
                                                                                                                                                                                         500,
                                                                                                                                                                                         &app,
                                                                                                                                                                                         [window,
                                                                                                                                                                                          directory,
                                                                                                                                                                                          &app,
                                                                                                                                                                                          saved,
                                                                                                                                                                                          treeSaved,
                                                                                                                                                                                          sourceSaved,
                                                                                                                                                                                          folderSaved,
                                                                                                                                                                                          browseSaved,
                                                                                                                                                                                          compactSaved,
                                                                                                                                                                                          scannerSaved,
                                                                                                                                                                                          scannerCompactSaved,
                                                                                                                                                                                          detailSaved] {
                                                                                                                                                                                             const bool reporterSaved =
                                                                                                                                                                                                 window
                                                                                                                                                                                                     ->grabWindow()
                                                                                                                                                                                                     .save(
                                                                                                                                                                                                         directory +
                                                                                                                                                                                                         "/exception-reporter.png");
                                                                                                                                                                                             window
                                                                                                                                                                                                 ->resize(
                                                                                                                                                                                                     760,
                                                                                                                                                                                                     620);
                                                                                                                                                                                             QTimer::singleShot(
                                                                                                                                                                                                 500,
                                                                                                                                                                                                 &app,
                                                                                                                                                                                                 [window,
                                                                                                                                                                                                  directory,
                                                                                                                                                                                                  &app,
                                                                                                                                                                                                  saved,
                                                                                                                                                                                                  treeSaved,
                                                                                                                                                                                                  sourceSaved,
                                                                                                                                                                                                  folderSaved,
                                                                                                                                                                                                  browseSaved,
                                                                                                                                                                                                  compactSaved,
                                                                                                                                                                                                  scannerSaved,
                                                                                                                                                                                                  scannerCompactSaved,
                                                                                                                                                                                                  detailSaved,
                                                                                                                                                                                                  reporterSaved] {
                                                                                                                                                                                                     const bool reporterCompactSaved =
                                                                                                                                                                                                         window
                                                                                                                                                                                                             ->grabWindow()
                                                                                                                                                                                                             .save(
                                                                                                                                                                                                                 directory +
                                                                                                                                                                                                                 "/exception-reporter-compact.png");
                                                                                                                                                                                                     QObject* reporterPage =
                                                                                                                                                                                                         window
                                                                                                                                                                                                             ->findChild<
                                                                                                                                                                                                                 QObject*>(
                                                                                                                                                                                                                 "exceptionReporterPage");
                                                                                                                                                                                                     if (reporterPage) {
                                                                                                                                                                                                         reporterPage
                                                                                                                                                                                                             ->setProperty(
                                                                                                                                                                                                                 "selectedFindingId",
                                                                                                                                                                                                                 "sample-finding-1");
                                                                                                                                                                                                         reporterPage
                                                                                                                                                                                                             ->setProperty(
                                                                                                                                                                                                                 "compactDetail",
                                                                                                                                                                                                                 true);
                                                                                                                                                                                                     }
                                                                                                                                                                                                     QTimer::
                                                                                                                                                                                                         singleShot(
                                                                                                                                                                                                             500, &app, [window, directory, &app, saved, treeSaved, sourceSaved, folderSaved, browseSaved, compactSaved, scannerSaved, scannerCompactSaved, detailSaved, reporterSaved, reporterCompactSaved, reporterPage] {
                                                                                                                                                                                                                 const bool reporterDetailCompactSaved =
                                                                                                                                                                                                                     window
                                                                                                                                                                                                                         ->grabWindow()
                                                                                                                                                                                                                         .save(
                                                                                                                                                                                                                             directory +
                                                                                                                                                                                                                             "/exception-reporter-detail-compact.png");
                                                                                                                                                                                                                 if (reporterPage) {
                                                                                                                                                                                                                     reporterPage
                                                                                                                                                                                                                         ->setProperty(
                                                                                                                                                                                                                             "compactDetail",
                                                                                                                                                                                                                             false);
                                                                                                                                                                                                                     const QObjectList descendants =
                                                                                                                                                                                                                         reporterPage
                                                                                                                                                                                                                             ->findChildren<
                                                                                                                                                                                                                                 QObject*>();
                                                                                                                                                                                                                     for (
                                                                                                                                                                                                                         QObject*
                                                                                                                                                                                                                             item :
                                                                                                                                                                                                                         descendants) {
                                                                                                                                                                                                                         const int contentYIndex =
                                                                                                                                                                                                                             item->metaObject()
                                                                                                                                                                                                                                 ->indexOfProperty(
                                                                                                                                                                                                                                     "contentY");
                                                                                                                                                                                                                         const int contentHeightIndex =
                                                                                                                                                                                                                             item->metaObject()
                                                                                                                                                                                                                                 ->indexOfProperty(
                                                                                                                                                                                                                                     "contentHeight");
                                                                                                                                                                                                                         if (contentYIndex >=
                                                                                                                                                                                                                                 0 &&
                                                                                                                                                                                                                             contentHeightIndex >=
                                                                                                                                                                                                                                 0) {
                                                                                                                                                                                                                             const double maxY =
                                                                                                                                                                                                                                 item->property(
                                                                                                                                                                                                                                         "contentHeight")
                                                                                                                                                                                                                                     .toDouble() -
                                                                                                                                                                                                                                 item->property(
                                                                                                                                                                                                                                         "height")
                                                                                                                                                                                                                                     .toDouble();
                                                                                                                                                                                                                             if (maxY >
                                                                                                                                                                                                                                 0) {
                                                                                                                                                                                                                                 item->setProperty(
                                                                                                                                                                                                                                     "contentY",
                                                                                                                                                                                                                                     maxY);
                                                                                                                                                                                                                                 break;
                                                                                                                                                                                                                             }
                                                                                                                                                                                                                         }
                                                                                                                                                                                                                     }
                                                                                                                                                                                                                 }
                                                                                                                                                                                                                 window
                                                                                                                                                                                                                     ->resize(
                                                                                                                                                                                                                         1440,
                                                                                                                                                                                                                         900);
                                                                                                                                                                                                                 QTimer::
                                                                                                                                                                                                                     singleShot(
                                                                                                                                                                                                                         500,
                                                                                                                                                                                                                         &app, [window, directory, &app, saved, treeSaved, sourceSaved, folderSaved, browseSaved, compactSaved, scannerSaved, scannerCompactSaved, detailSaved, reporterSaved, reporterCompactSaved, reporterDetailCompactSaved] {
                                                                                                                                                                                                                             const bool reporterArtifactsSaved =
                                                                                                                                                                                                                                 window
                                                                                                                                                                                                                                     ->grabWindow()
                                                                                                                                                                                                                                     .save(
                                                                                                                                                                                                                                         directory +
                                                                                                                                                                                                                                         "/exception-reporter-artifacts.png");
                                                                                            const bool previousCapturesSaved =
                                                                                                saved && treeSaved && sourceSaved && folderSaved && browseSaved && compactSaved && scannerSaved && scannerCompactSaved && detailSaved && reporterSaved && reporterCompactSaved && reporterDetailCompactSaved && reporterArtifactsSaved;
                                                                                            QObject* crashDialog =
                                                                                                window
                                                                                                    ->findChild<
                                                                                                        QObject*>(
                                                                                                        "crashReportDialog");
                                                                                            if (crashDialog) {
                                                                                                crashDialog
                                                                                                    ->setProperty(
                                                                                                        "summary",
                                                                                                        "ScriptHook logged STATUS_ACCESS_VIOLATION in ExampleMod.asi. RDR 2 is still running.");
                                                                                                crashDialog
                                                                                                    ->setProperty(
                                                                                                        "excerpt",
                                                                                                        "[16:09:02] Exception Caught\n[16:09:02] Faulting Fiber: ExampleMod.asi\n[16:09:02] Exception Type: STATUS_ACCESS_VIOLATION\n[16:09:02] [Error] [SCRIPT] ExampleMod.asi caused an error!");
                                                                                                crashDialog
                                                                                                    ->setProperty(
                                                                                                        "excerptSource",
                                                                                                        "ScriptHookRDR2.log");
                                                                                                crashDialog
                                                                                                    ->setProperty(
                                                                                                        "safeModeAvailable",
                                                                                                        false);
                                                                                                crashDialog
                                                                                                    ->setProperty(
                                                                                                        "gameRunning",
                                                                                                        true);
                                                                                                crashDialog
                                                                                                    ->setProperty(
                                                                                                        "crashFilePaths",
                                                                                                        QStringList{});
                                                                                                crashDialog
                                                                                                    ->setProperty(
                                                                                                        "protonCrashFilePaths",
                                                                                                        QStringList{QStringLiteral(
                                                                                                            "Sample: report_2026_11_30.tar.gz")});
                                                                                                QMetaObject::invokeMethod(
                                                                                                    crashDialog,
                                                                                                    "open");
                                                                                                QTimer::singleShot(
                                                                                                    300,
                                                                                                    &app,
                                                                                                    [window,
                                                                                                     directory,
                                                                                                     &app,
                                                                                                     previousCapturesSaved] {
                                                                                                        const bool crashDialogSaved =
                                                                                                            window
                                                                                                                ->grabWindow()
                                                                                                                .save(
                                                                                                                    directory +
                                                                                                                    "/exception-crash-dialog.png");
                                                                                                        window
                                                                                                            ->resize(
                                                                                                                900,
                                                                                                                740);
                                                                                                        QTimer::singleShot(
                                                                                                            300,
                                                                                                            &app,
                                                                                                            [window,
                                                                                                             directory,
                                                                                                             &app,
                                                                                                             previousCapturesSaved,
                                                                                                             crashDialogSaved] {
                                                                                                                const bool compactDialogSaved =
                                                                                                                    window
                                                                                                                        ->grabWindow()
                                                                                                                        .save(
                                                                                                                            directory +
                                                                                                                            "/exception-crash-dialog-compact.png");
                                                                                                                std::printf(
                                                                                                                    "Visual review captures saved to %s\n",
                                                                                                                    qPrintable(directory));
                                                                                                                app.exit(previousCapturesSaved &&
                                                                                                                         crashDialogSaved &&
                                                                                                                         compactDialogSaved
                                                                                                                             ? 0
                                                                                                                             : 2);
                                                                                                            });
                                                                                                    });
                                                                                                return;
                                                                                            }
                                                                                            std::printf(
                                                                                                "Visual review captures saved to %s\n",
                                                                                                qPrintable(directory));
                                                                                            app.exit(previousCapturesSaved ? 0 : 2);
                                                                                                                                                                                                                         });
                                                                                                                                                                                                             });
                                                                                                                                                                                                 });
                                                                                                                                                                                         });
                                                                                                                                                                                 });
                                                                                                                                                                         });
                                                                                                                                                  });
                                                                                                                                      });
                                                                                                               });
                                                                                            });
                                                                     });
                                              });
                       });
    }
    return app.exec();
}
