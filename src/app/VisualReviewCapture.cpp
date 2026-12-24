#include "VisualReviewCapture.h"

#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickWindow>
#include <QTimer>
#include <cstdio>

#include "nexus/NexusModsController.h"

void runVisualReviewCaptures(QGuiApplication& app, QQmlApplicationEngine& engine,
                             NexusModsController& nexusModsController) {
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
                    {"sources", QVariantList{QVariantMap{{"id", "lml:sample ranch effects"},
                                                         {"name", "Sample Ranch Effects"},
                                                         {"activation", "enabled"},
                                                         {"kind", "LML"},
                                                         {"path", "lml/Sample Ranch Effects"},
                                                         {"synthetic", false}},
                                             QVariantMap{{"id", "lml:sample stable pack"},
                                                         {"name", "Sample Stable Pack"},
                                                         {"activation", "enabled"},
                                                         {"kind", "LML"},
                                                         {"path", "lml/Sample Stable Pack"},
                                                         {"synthetic", false}}}},
                    {"evidencePaths", QStringList{"lml/Sample Ranch Effects/install.xml",
                                                  "lml/Sample Stable Pack/horse.meta"}},
                    {"expectedWinner", ""}},
                QVariantMap{
                    {"category", "IDENTICAL_DUPLICATE"},
                    {"description", "Sample: two mods supply the same file contents."},
                    {"resourceId", "update:/common/data/camp.meta"},
                    {"sourceModIds", QStringList{"Sample Ranch Effects", "Sample Camp Pack"}},
                    {"sources", QVariantList{QVariantMap{{"id", "lml:sample ranch effects"},
                                                         {"name", "Sample Ranch Effects"},
                                                         {"activation", "enabled"},
                                                         {"kind", "LML"},
                                                         {"path", "lml/Sample Ranch Effects"},
                                                         {"synthetic", false}},
                                             QVariantMap{{"id", "legacy:stream"},
                                                         {"name", "LML stream folder"},
                                                         {"activation", "enabled"},
                                                         {"kind", "LEGACY"},
                                                         {"path", "lml/stream"},
                                                         {"synthetic", true}}}},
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
        QTimer::singleShot(1900, &app, [&app, window, directory, &nexusModsController] {
            window->grabWindow().save(directory + "/dependencies.png");
            // Capture-only sample scan with no dinput8.dll ASI loader to show the
            // Vulkan OptiScaler block and its recovery guidance.
            if (QObject* dependenciesPage = window->findChild<QObject*>("dependenciesPage")) {
                dependenciesPage->setProperty("gameFolderSelected", true);
                if (QObject* catalog = dependenciesPage->findChild<QObject*>("dependencyCatalog")) {
                    catalog->setProperty(
                        "scan",
                        QVariantMap{{"scannedAt", QStringLiteral("Sample scan · visual preview")},
                                    {"optiscaler", false},
                                    {"optiscalerEvidence", QStringList{}},
                                    {"scripthook", false},
                                    {"scripthookEvidence", QStringList{}},
                                    {"lml", false},
                                    {"lmlEvidence", QStringList{}},
                                    {"dinput8Loader", false},
                                    {"dinput8LoaderEvidence", QStringList{}}});
                }
            }
            window->grabWindow().save(directory + "/dependencies-blocked.png");
            const QVariantList mods = window->property("mods").toList();
            for (int index = 0; index < mods.size(); ++index) {
                const QVariantMap mod = mods.at(index).toMap();
                const QVariantMap nexus = mod.value("nexus").toMap();
                const QString modId = nexus.value("modId").toString();
                if (modId.isEmpty())
                    continue;
                window->setProperty("selectedIndex", index);
                nexusModsController.showVisualReviewReaderSample(modId,
                                                                 mod.value("name").toString());
                break;
            }
            window->setProperty("page", 0);
            if (QObject* inventoryPage = window->findChild<QObject*>("inventoryPage"))
                QMetaObject::invokeMethod(inventoryPage, "showModOverview");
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
            window->setProperty("selectedIndex", 0);
            if (QObject* modDetail = window->findChild<QObject*>("modDetail"))
                modDetail->setProperty("activeTab", 1);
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
        QTimer::singleShot(5000, &app, [window, directory, &app] {
            const bool saved = window->grabWindow().save(directory + "/about-compact.png");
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
            const QStringList included{"RanchEffects.asi", "lml/Ranch Effects/install.xml",
                                       "lml/Ranch Effects/stream/horsecoat.ytd", "settings.ini",
                                       "session.log"};
            QVariantList resultFiles;
            for (const QString& file : files)
                resultFiles.append(QVariantMap{{"sourcePath", file}, {"path", file}});
            if (QObject* packageImport = window->findChild<QObject*>("packageImport")) {
                QVariantList conflicts;
                for (int index = 0; index < 12; ++index)
                    conflicts.append(QStringLiteral("lml/Existing Mod/files/replaced-file-%1.dat")
                                         .arg(index + 1));
                const QVariantMap fomodSample{
                    {"moduleName", "Sample FOMOD package"},
                    {"moduleImageUrl", ""},
                    {"moduleDependenciesMet", true},
                    {"moduleDependencyText", ""},
                    {"steps",
                     QVariantList{
                         QVariantMap{{"name", "Coat variant"},
                                     {"visible", true},
                                     {"stepIndex", 0},
                                     {"groups",
                                      QVariantList{QVariantMap{
                                          {"name", "Coat variant"},
                                          {"type", "SelectExactlyOne"},
                                          {"visible", true},
                                          {"stepIndex", 0},
                                          {"groupIndex", 0},
                                          {"plugins",
                                           QVariantList{
                                               QVariantMap{{"name", "Blue coat"},
                                                           {"description", "Blue roan coat files."},
                                                           {"imageUrl", ""},
                                                           {"typeName", "Recommended"},
                                                           {"selected", true},
                                                           {"locked", false},
                                                           {"usable", true},
                                                           {"dependenciesMet", true},
                                                           {"dependencyText", ""},
                                                           {"fileCount", 2},
                                                           {"stepIndex", 0},
                                                           {"groupIndex", 0},
                                                           {"pluginIndex", 0}},
                                               QVariantMap{{"name", "Red coat"},
                                                           {"description", "Red roan coat files."},
                                                           {"imageUrl", ""},
                                                           {"typeName", "Optional"},
                                                           {"selected", false},
                                                           {"locked", false},
                                                           {"usable", true},
                                                           {"dependenciesMet", true},
                                                           {"dependencyText", ""},
                                                           {"fileCount", 2},
                                                           {"stepIndex", 0},
                                                           {"groupIndex", 0},
                                                           {"pluginIndex", 1}}}}}}}},
                         QVariantMap{
                             {"name", "Extras"},
                             {"visible", true},
                             {"stepIndex", 1},
                             {"groups",
                              QVariantList{QVariantMap{
                                  {"name", "Extras"},
                                  {"type", "SelectAny"},
                                  {"visible", true},
                                  {"stepIndex", 1},
                                  {"groupIndex", 0},
                                  {"plugins",
                                   QVariantList{
                                       QVariantMap{{"name", "Large trees"},
                                                   {"description", "Taller background trees."},
                                                   {"imageUrl", ""},
                                                   {"typeName", "Optional"},
                                                   {"selected", true},
                                                   {"locked", false},
                                                   {"usable", true},
                                                   {"dependenciesMet", true},
                                                   {"dependencyText", ""},
                                                   {"fileCount", 1},
                                                   {"stepIndex", 1},
                                                   {"groupIndex", 0},
                                                   {"pluginIndex", 0}},
                                       QVariantMap{{"name", "Extra sound pack"},
                                                   {"description", "Needs the base sound pack."},
                                                   {"imageUrl", ""},
                                                   {"typeName", "Optional"},
                                                   {"selected", false},
                                                   {"locked", false},
                                                   {"usable", true},
                                                   {"dependenciesMet", false},
                                                   {"dependencyText",
                                                    "Requires audio/base.dat (not found "
                                                    "in the game folder)"},
                                                   {"fileCount", 1},
                                                   {"stepIndex", 1},
                                                   {"groupIndex", 0},
                                                   {"pluginIndex", 1}}}}}}}}}}};
                packageImport->setProperty(
                    "packagePreview", QVariantMap{{"suggestedTarget", "FOMOD"},
                                                  {"fomod", fomodSample},
                                                  {"fomodError", ""},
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
                packageImport->setProperty("packagePath", QStringLiteral("sample-package.zip"));
                packageImport->setProperty("packageName", QStringLiteral("Sample package"));
                packageImport->setProperty("packageTarget", QStringLiteral("FOMOD"));
                packageImport->setProperty("packageDialogMode", QStringLiteral("preview"));
            }
            QTimer::singleShot(500, &app, [window, directory, &app, saved, files, included] {
                const bool treeSaved = window->grabWindow().save(directory + "/package-tree.png");
                if (QObject* browser = window->findChild<QObject*>("browseModule")) {
                    browser->setProperty("files", files);
                    browser->setProperty("includedFiles", included);
                    browser->setProperty("mode", QStringLiteral("package"));
                    browser->setProperty("selectedPath", QStringLiteral("docs/README.md"));
                    browser->setProperty("selectedText",
                                         QStringLiteral("# Ranch Effects\n\nCopy the lml "
                                                        "folder into the game "
                                                        "directory.\n\nFor the optional ASI "
                                                        "plugin, keep "
                                                        "RanchEffects.asi beside RDR2.exe."));
                    browser->setProperty("textLoaded", true);
                    browser->setProperty("textError", QString{});
                }
                QTimer::singleShot(500, &app, [window, directory, &app, saved, treeSaved] {
                    const bool sourceSaved = window->grabWindow().save(directory + "/package-"
                                                                                   "source.png");
                    if (QObject* browser = window->findChild<QObject*>("browseModul"
                                                                       "e")) {
                        browser->setProperty("allowFolderSelect"
                                             "ion",
                                             true);
                        browser->setProperty("selectedFolderPat"
                                             "h",
                                             QStringLiteral("lml/Ranch "
                                                            "Effects"));
                        browser->setProperty("mode", QStringLiteral("package"));
                    }
                    QTimer::singleShot(
                        500, &app, [window, directory, &app, saved, treeSaved, sourceSaved] {
                            const bool folderSaved =
                                window->grabWindow().save(directory + "/package-folder-picker.png");
                            if (QObject* browser = window->findChild<QObject*>("browseModule")) {
                                browser->setProperty("allowFolderSelection", false);
                                browser->setProperty("selectedPath", QString{});
                                browser->setProperty("selectedText", QString{});
                                browser->setProperty("textLoaded", false);
                                browser->setProperty("mode", QStringLiteral("filesystem"));
                                browser->setProperty("currentPath", QDir::currentPath());
                            }
                            QTimer::singleShot(
                                500, &app,
                                [window, directory, &app, saved, treeSaved, sourceSaved,
                                 folderSaved] {
                                    const bool browseSaved = window->grabWindow().save(
                                        directory + "/browse-filesystem.png");
                                    if (QObject* browser =
                                            window->findChild<QObject*>("browseModule"))
                                        browser->setProperty("mode", QString{});
                                    window->resize(760, 620);
                                    QTimer::singleShot(500, &app,
                                                       [window, directory, &app, saved, treeSaved,
                                                        sourceSaved, folderSaved, browseSaved] {
                                                           const bool compactSaved =
                                                               window->grabWindow().save(
                                                                   directory +
                                                                   "/package-tree-compact."
                                                                   "png");
                                                           window->setProperty("page", 3);
                                                           window->resize(1440, 900);
                                                           QTimer::singleShot(500, &app,
                                                                              [window, directory,
                                                                               &app, saved,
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
                                                                                  window->resize(
                                                                                      760, 620);
                                                                                  QTimer::singleShot(500,
                                                                                                     &app, [window, directory, &app, saved, treeSaved, sourceSaved, folderSaved, browseSaved, compactSaved, scannerSaved] {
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
                                                                                                                                                     reporterSaved,
                                                                                                                                                     reporterCompactSaved,
                                                                                                                                                     reporterPage] {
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
                                                                                                                                                             reporterSaved,
                                                                                                                                                             reporterCompactSaved,
                                                                                                                                                             reporterDetailCompactSaved] {
                                                                                                                                                                const bool reporterArtifactsSaved =
                                                                                                                                                                    window
                                                                                                                                                                        ->grabWindow()
                                                                                                                                                                        .save(
                                                                                                                                                                            directory +
                                                                                                                                                                            "/exception-reporter-artifacts.png");
                                                                                                                                                                const bool previousCapturesSaved =
                                                                                                                                                                    saved &&
                                                                                                                                                                    treeSaved &&
                                                                                                                                                                    sourceSaved &&
                                                                                                                                                                    folderSaved &&
                                                                                                                                                                    browseSaved &&
                                                                                                                                                                    compactSaved &&
                                                                                                                                                                    scannerSaved &&
                                                                                                                                                                    scannerCompactSaved &&
                                                                                                                                                                    detailSaved &&
                                                                                                                                                                    reporterSaved &&
                                                                                                                                                                    reporterCompactSaved &&
                                                                                                                                                                    reporterDetailCompactSaved &&
                                                                                                                                                                    reporterArtifactsSaved;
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
                                                                                                                                                                                        qPrintable(
                                                                                                                                                                                            directory));
                                                                                                                                                                                    app.exit(
                                                                                                                                                                                        previousCapturesSaved &&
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
                                                                                                                                                                    qPrintable(
                                                                                                                                                                        directory));
                                                                                                                                                                app.exit(
                                                                                                                                                                    previousCapturesSaved
                                                                                                                                                                        ? 0
                                                                                                                                                                        : 2);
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
    const auto downloadsCaptureIndex = args.indexOf("--capture-downloads");
    if (downloadsCaptureIndex >= 0 && downloadsCaptureIndex + 1 < args.size()) {
        const QString& directory = args.at(downloadsCaptureIndex + 1);
        QDir().mkpath(directory);
        nexusModsController.showVisualReviewDownloadsSample();
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        QTimer::singleShot(500, &app, [window, directory, &app] {
            if (!window) {
                app.exit(2);
                return;
            }
            window->setProperty("gamePath", QStringLiteral("Sample game folder"));
            window->setProperty("gameFolderSelected", true);
            window->setProperty("page", 7);
            QTimer::singleShot(400, &app, [window, directory, &app] {
                const bool saved = window->grabWindow().save(directory + "/downloads.png");
                if (QObject* downloadsPage = window->findChild<QObject*>("downloadsPage"))
                    downloadsPage->setProperty("tabIndex", 1);
                QTimer::singleShot(400, &app, [window, directory, &app, saved] {
                    const bool updatesSaved =
                        window->grabWindow().save(directory + "/downloads-updates.png");
                    if (QObject* downloadsPage = window->findChild<QObject*>("downloadsPage"))
                        downloadsPage->setProperty("tabIndex", 0);
                    window->resize(760, 620);
                    QTimer::singleShot(400, &app, [window, directory, &app, saved, updatesSaved] {
                        const bool compactSaved =
                            window->grabWindow().save(directory + "/downloads-compact.png");
                        std::printf("Downloads captures saved to %s\n", qPrintable(directory));
                        app.exit(saved && updatesSaved && compactSaved ? 0 : 2);
                    });
                });
            });
        });
    }
    const auto presetCaptureIndex = args.indexOf("--capture-preset-manager");
    if (presetCaptureIndex >= 0 && presetCaptureIndex + 1 < args.size()) {
        const QString& directory = args.at(presetCaptureIndex + 1);
        QDir().mkpath(directory);
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        QTimer::singleShot(500, &app, [window, &engine, directory, &app] {
            QObject* manager =
                engine.rootObjects().first()->findChild<QObject*>(QStringLiteral("presetManager"));
            if (!window || !manager || !QMetaObject::invokeMethod(manager, "open")) {
                app.exit(2);
                return;
            }
            QTimer::singleShot(400, &app, [window, manager, directory, &app] {
                const bool emptySaved =
                    window->grabWindow().save(directory + QStringLiteral("/presets-empty.png"));
                manager->setProperty("presetName", QStringLiteral("Essentials"));
                QObject* selection =
                    manager->findChild<QObject*>(QStringLiteral("presetMemberSelection"));
                if (!selection || !QMetaObject::invokeMethod(selection, "openSelection")) {
                    app.exit(2);
                    return;
                }
                QTimer::singleShot(300, &app, [window, directory, &app, emptySaved] {
                    const bool selectionSaved = window->grabWindow().save(
                        directory + QStringLiteral("/presets-selection.png"));
                    std::printf("Preset manager captures saved to %s\n", qPrintable(directory));
                    app.exit(emptySaved && selectionSaved ? 0 : 2);
                });
            });
        });
    }
}
