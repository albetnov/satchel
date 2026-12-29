#include <QtTest>

#include "../src/app/mods/ModCatalogStore.h"
#include "../src/app/mods/ModController.h"
#include "../src/app/mods/ModDeletionService.h"
#include "../src/app/mods/ModPackageService.h"
#include "../src/app/storage/AppDatabase.h"

#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <algorithm>
#include <memory>

#include <archive.h>
#include <archive_entry.h>

namespace {
bool writeFile(const QString& path, const QByteArray& contents) {
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

QByteArray readFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

std::unique_ptr<AppDatabase> makeDatabase(const QTemporaryDir& root) {
    auto database = std::make_unique<AppDatabase>(root.filePath("satchel.sqlite"));
    return database->open() ? std::move(database) : nullptr;
}

bool writeZip(const QString& path) {
    struct archive* writer = archive_write_new();
    archive_write_set_format_zip(writer);
    const QByteArray encodedPath = QFile::encodeName(path);
    if (archive_write_open_filename(writer, encodedPath.constData()) != ARCHIVE_OK) {
        archive_write_free(writer);
        return false;
    }
    const auto addEntry = [writer](const char* name, const QByteArray& data, bool directory) {
        struct archive_entry* entry = archive_entry_new();
        archive_entry_set_pathname(entry, name);
        archive_entry_set_filetype(entry, directory ? AE_IFDIR : AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        archive_entry_set_size(entry, data.size());
        const bool wrote =
            archive_write_header(writer, entry) == ARCHIVE_OK &&
            (directory || archive_write_data(writer, data.constData(), data.size()) == data.size());
        archive_entry_free(entry);
        return wrote;
    };
    const bool wrote = addEntry("BountyExpansion.asi", "plugin!", false) &&
                       addEntry("BountyExpansion/", {}, true) &&
                       addEntry("BountyExpansion/settings.ini", "[Bounty]\n", false) &&
                       addEntry("Readme.txt", "Bounty expansion", false);
    const bool closed = archive_write_close(writer) == ARCHIVE_OK;
    archive_write_free(writer);
    return wrote && closed;
}
} // namespace

class ModControllerTests final : public QObject {
    Q_OBJECT

  private slots:
    void initTestCase() {
        // AppLocalDataLocation/AppDataLocation must resolve under a temp dir on
        // every platform (XDG_DATA_HOME is ignored by Qt on Windows).
        QStandardPaths::setTestModeEnabled(true);
    }

    void catalogStoreRoundTripsOverrides() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        AppDatabase database(root.filePath("satchel.sqlite"));
        QVERIFY(database.open());
        const QString game = root.filePath("game");
        const QVariantList mods{QVariantMap{{"key", "ASI:sample.asi"},
                                            {"name", "sample"},
                                            {"type", "ASI"},
                                            {"path", "sample.asi"},
                                            {"enabled", true},
                                            {"state", "enabled"},
                                            {"iniPath", QString{}}}};
        const QVariantList files{QVariantMap{{"path", "config.ini"}, {"kind", "ini"}}};
        const QVariantMap overrides{
            {"ASI:sample.asi", QVariantMap{{"name", "Renamed"}, {"ini", "config.ini"}}}};
        ModCatalogStore store(database);
        QVERIFY(store.save(game, "now", mods, files, overrides, {}));
        QVERIFY(store.hasSavedScan(game));

        const ModCatalogStore::State restored = store.load(game);
        QVERIFY(restored.hasScan);
        QCOMPARE(restored.scannedAt, QStringLiteral("now"));
        const QVariantList visible =
            ModCatalogStore::applyOverrides(restored.baseMods, restored.files, restored.overrides);
        const QVariantMap mod = visible.constFirst().toMap();
        QCOMPARE(mod.value("name").toString(), QStringLiteral("Renamed"));
        QCOMPARE(mod.value("iniPath").toString(), QStringLiteral("config.ini"));
        QCOMPARE(mod.value("iniSource").toString(), QStringLiteral("manual"));
    }

    void filtersModsThroughSqlBackedQuery() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        AppDatabase database(root.filePath("satchel.sqlite"));
        QVERIFY(database.open());
        const QString game = root.filePath("game");
        const QVariantList mods{
            QVariantMap{{"key", "ASI:alpha.asi"},
                        {"name", "Alpha"},
                        {"stem", "alpha"},
                        {"type", "ASI"},
                        {"path", "alpha.asi"},
                        {"enabled", true},
                        {"state", "enabled"},
                        {"components", QVariantList{QVariantMap{{"key", "ASI:alpha.asi"},
                                                                {"type", "ASI"},
                                                                {"path", "alpha.asi"},
                                                                {"state", "enabled"}}}}},
            QVariantMap{{"key", "LML:lml/beta"},
                        {"name", "Beta"},
                        {"stem", "beta"},
                        {"type", "LML"},
                        {"path", "lml/Beta"},
                        {"enabled", false},
                        {"state", "disabled"},
                        {"members", QStringList{"lml/Beta/beta_horse.ydr"}},
                        {"components", QVariantList{QVariantMap{{"key", "LML:lml/beta"},
                                                                {"type", "LML"},
                                                                {"path", "lml/Beta"},
                                                                {"state", "disabled"}}}}}};
        QVERIFY(ModCatalogStore(database).save(game, "now", mods, {}, {}, {}));

        ModController controller(database);
        controller.setGamePath(game);
        QCOMPARE(controller.mods().size(), 2);
        QCOMPARE(controller.filteredMods().size(), 2);

        controller.setModFilters(QStringLiteral("horse"), 0, 0);
        QCOMPARE(controller.filteredMods().size(), 1);
        QCOMPARE(controller.filteredMods().constFirst().toMap().value("key").toString(),
                 QStringLiteral("LML:lml/beta"));

        controller.setModFilters(QString{}, 1, 0);
        QCOMPARE(controller.filteredMods().size(), 1);
        QCOMPARE(controller.filteredMods().constFirst().toMap().value("key").toString(),
                 QStringLiteral("ASI:alpha.asi"));

        controller.setModFilters(QString{}, 0, 2);
        QCOMPARE(controller.filteredMods().size(), 1);
        QCOMPARE(controller.filteredMods().constFirst().toMap().value("key").toString(),
                 QStringLiteral("LML:lml/beta"));

        controller.setModFilters(QStringLiteral("missing"), 0, 0);
        QVERIFY(controller.filteredMods().isEmpty());
    }

    void packageServiceInspectsFolder() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString source = root.filePath("package");
        const QString stage = root.filePath("stage");
        QVERIFY(writeFile(source + "/sample.asi", "plugin"));
        const auto result = ModPackageService::inspect(source, stage);
        QVERIFY2(result.preview.value("error").toString().isEmpty(),
                 qPrintable(result.preview.value("error").toString()));
        QCOMPARE(result.files, QStringList{QStringLiteral("sample.asi")});
        QCOMPARE(result.preview.value("suggestedTarget").toString(), QStringLiteral("ASI"));
        QCOMPARE(readFile(stage + "/sample.asi"), QByteArray("plugin"));
    }

    void packageServicePreviewsMixedLayout() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString source = root.filePath("package");
        const QString stage = root.filePath("stage");
        QVERIFY(writeFile(source + "/sample.asi", "plugin"));
        QVERIFY(writeFile(source + "/lml/Wrapper/install.xml", "<Install/>"));
        QVERIFY(writeFile(source + "/lml/Wrapper/content.ydr", "asset"));
        const auto inspection = ModPackageService::inspect(source, stage);
        QVERIFY2(inspection.preview.value("error").toString().isEmpty(),
                 qPrintable(inspection.preview.value("error").toString()));

        ModPackageService service;
        service.beginInspection();
        service.acceptInspection(inspection);
        const QVariantMap preview = service.previewTarget(root.path(), "MIXED", "Mixed Mod");
        QVERIFY2(preview.value("error").toString().isEmpty(),
                 qPrintable(preview.value("error").toString()));
        QVERIFY(preview.value("mixedLayout").toBool());
        QCOMPARE(preview.value("lmlFolders").toStringList(),
                 QStringList{QStringLiteral("Wrapper")});
    }

    void packageServicePreservesGameRootLayout() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString game = root.filePath("game");
        const QString source = root.filePath("package");
        QVERIFY(writeFile(game + "/RDR2.exe", "game"));
        QVERIFY(writeFile(game + "/lml/mods.xml", "<Mods/>"));
        QVERIFY(writeFile(source + "/lml/1907/install.xml", "<Install/>"));
        QVERIFY(writeFile(source + "/lml/1907/stream/zombie.ydr", "asset"));
        QVERIFY(writeFile(source + "/NA/map.ydr", "map"));
        QVERIFY(writeFile(source + "/NA/data.meta", "meta"));
        QVERIFY(writeFile(source + "/README.md", "instructions"));

        auto database = makeDatabase(root);
        QVERIFY(database);
        ModController controller(*database);
        controller.setGamePath(game);
        QSignalSpy inspected(&controller, &ModController::packageInspected);
        controller.inspectPackageAsync(source);
        QVERIFY(inspected.wait(5000));
        const QVariantMap preview = inspected.takeFirst().at(0).toMap();
        QVERIFY2(preview.value("error").toString().isEmpty(),
                 qPrintable(preview.value("error").toString()));
        QCOMPARE(preview.value("suggestedTarget").toString(), QStringLiteral("MIXED"));
        const QStringList included = preview.value("includedFiles").toStringList();
        QVERIFY(included.contains(QStringLiteral("NA/map.ydr")));
        QVERIFY(included.contains(QStringLiteral("NA/data.meta")));
        QVERIFY(!included.contains(QStringLiteral("README.md")));

        QSignalSpy completed(&controller, &ModController::importFinished);
        controller.importPackage(source, "MIXED", "Undead Nightmare II");
        QVERIFY(completed.wait(5000));
        const auto result = completed.takeFirst();
        QVERIFY2(result.at(0).toBool(), qPrintable(result.at(1).toString()));
        QCOMPARE(readFile(game + "/lml/1907/install.xml"), QByteArray("<Install/>"));
        QCOMPARE(readFile(game + "/lml/1907/stream/zombie.ydr"), QByteArray("asset"));
        QCOMPARE(readFile(game + "/NA/map.ydr"), QByteArray("map"));
        QCOMPARE(readFile(game + "/NA/data.meta"), QByteArray("meta"));
        QVERIFY(!QFileInfo::exists(game + "/lml/Undead Nightmare II"));
        QFile xml(game + "/lml/mods.xml");
        QVERIFY(xml.open(QIODevice::ReadOnly));
        QDomDocument document;
        QVERIFY(document.setContent(&xml));
        const QDomElement entry = document.elementsByTagName("Mod").at(0).toElement();
        QCOMPARE(entry.attribute("folder"), QStringLiteral("1907"));

        QCOMPARE(controller.mods().size(), 1);
        const QVariantMap installed = controller.mods().constFirst().toMap();
        QCOMPARE(installed.value("type").toString(), QStringLiteral("Mixed"));
        QCOMPARE(installed.value("bundleLabel").toString(),
                 QStringLiteral("1 LML · 1 root folder"));
        const QVariantList components = installed.value("components").toList();
        QCOMPARE(components.size(), 2);
        bool hasLml = false;
        bool hasRoot = false;
        for (const QVariant& componentValue : components) {
            const QVariantMap component = componentValue.toMap();
            if (component.value("type").toString() == "LML") {
                hasLml = true;
                QCOMPARE(component.value("path").toString(), QStringLiteral("lml/1907"));
            } else if (component.value("type").toString() == "ROOT") {
                hasRoot = true;
                QCOMPARE(component.value("path").toString(), QStringLiteral("NA"));
                QCOMPARE(component.value("key").toString(), QStringLiteral("ROOT:na"));
                QVERIFY(!component.value("canToggle").toBool());
            }
        }
        QVERIFY(hasLml);
        QVERIFY(hasRoot);
    }

    void mixedBundleToggleAllControlsManageableComponents() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        qputenv("XDG_DATA_HOME", root.path().toUtf8());
        const QString game = root.filePath("game");
        const QString package = root.filePath("package");
        QVERIFY(writeFile(game + "/RDR2.exe", "game"));
        QVERIFY(writeFile(game + "/lml/mods.xml", "<Mods/>"));
        QVERIFY(writeFile(package + "/plugin.asi", "plugin"));
        QVERIFY(writeFile(package + "/lml/MyMod/install.xml", "<Install/>"));
        QVERIFY(writeFile(package + "/lml/MyMod/content.ydr", "asset"));

        auto database = makeDatabase(root);
        QVERIFY(database);
        ModController controller(*database);
        controller.setGamePath(game);
        QSignalSpy inspected(&controller, &ModController::packageInspected);
        controller.inspectPackageAsync(package);
        QVERIFY(inspected.wait(5000));
        QSignalSpy completed(&controller, &ModController::importFinished);
        controller.importPackage(package, "MIXED", "Bundle");
        QVERIFY(completed.wait(5000));
        const auto importResult = completed.takeFirst();
        QVERIFY2(importResult.at(0).toBool(), qPrintable(importResult.at(1).toString()));
        QCOMPARE(controller.mods().size(), 1);

        const QVariantMap mod = controller.mods().constFirst().toMap();
        QCOMPARE(mod.value("type").toString(), QStringLiteral("Mixed"));
        QCOMPARE(mod.value("components").toList().size(), 2);
        const QString modKey = mod.value("key").toString();
        QVERIFY(controller.setModEnabled(modKey, false));
        QVERIFY(QFileInfo::exists(game + "/plugin.asi.disabled"));
        QVERIFY(!QFileInfo::exists(game + "/plugin.asi"));
        QFile xml(game + "/lml/mods.xml");
        QVERIFY(xml.open(QIODevice::ReadOnly));
        QDomDocument document;
        QVERIFY(document.setContent(&xml));
        QCOMPARE(document.elementsByTagName("Enabled").at(0).toElement().text(),
                 QStringLiteral("false"));
        QCOMPARE(controller.mods().constFirst().toMap().value("state").toString(),
                 QStringLiteral("disabled"));
        for (const QVariant& component :
             controller.mods().constFirst().toMap().value("components").toList()) {
            QVERIFY(!component.toMap().value("enabled").toBool());
            QCOMPARE(component.toMap().value("state").toString(), QStringLiteral("disabled"));
        }
        // Windows blocks QSaveFile's rename while mods.xml is open.
        xml.close();

        QVERIFY(controller.setModEnabled(modKey, true));
        QVERIFY(QFileInfo::exists(game + "/plugin.asi"));
        QVERIFY(!QFileInfo::exists(game + "/plugin.asi.disabled"));
        QFile restoredXml(game + "/lml/mods.xml");
        QVERIFY(restoredXml.open(QIODevice::ReadOnly));
        QDomDocument restoredDocument;
        QVERIFY(restoredDocument.setContent(&restoredXml));
        QCOMPARE(restoredDocument.elementsByTagName("Enabled").at(0).toElement().text(),
                 QStringLiteral("true"));
        QCOMPARE(controller.mods().constFirst().toMap().value("state").toString(),
                 QStringLiteral("enabled"));
    }

    void mixedBundleToggleAllRollsBackOnFailure() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        qputenv("XDG_DATA_HOME", root.path().toUtf8());
        const QString game = root.filePath("game");
        const QString package = root.filePath("package");
        QVERIFY(writeFile(game + "/RDR2.exe", "game"));
        QVERIFY(writeFile(game + "/lml/mods.xml", "<Mods/>"));
        QVERIFY(writeFile(package + "/plugin.asi", "plugin"));
        QVERIFY(writeFile(package + "/lml/MyMod/install.xml", "<Install/>"));
        QVERIFY(writeFile(package + "/lml/MyMod/content.ydr", "asset"));

        auto database = makeDatabase(root);
        QVERIFY(database);
        ModController controller(*database);
        controller.setGamePath(game);
        QSignalSpy inspected(&controller, &ModController::packageInspected);
        controller.inspectPackageAsync(package);
        QVERIFY(inspected.wait(5000));
        QSignalSpy completed(&controller, &ModController::importFinished);
        controller.importPackage(package, "MIXED", "Bundle");
        QVERIFY(completed.wait(5000));
        QVERIFY(completed.takeFirst().at(0).toBool());
        const QString modKey = controller.mods().constFirst().toMap().value("key").toString();
        QVERIFY(QDir(game + "/lml/MyMod").removeRecursively());

        QVERIFY(!controller.setModEnabled(modKey, false));
        QVERIFY(!controller.error().isEmpty());
        QVERIFY(QFileInfo::exists(game + "/plugin.asi"));
        QVERIFY(!QFileInfo::exists(game + "/plugin.asi.disabled"));
        const QVariantMap mod = controller.mods().constFirst().toMap();
        QCOMPARE(mod.value("state").toString(), QStringLiteral("enabled"));
        QVERIFY(mod.value("components").toList().constFirst().toMap().value("enabled").toBool());
    }

    void importedDirectLmlFilesJoinBundleToggleAndDeletion() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        qputenv("XDG_DATA_HOME", root.path().toUtf8());
        const QString game = root.filePath("game");
        const QString package = root.filePath("package");
        const QString replacePath = QStringLiteral(
            "lml/replace/update/x64/patch/textures/ui/ui_startup_textures/landing_page.ytd");
        QVERIFY(writeFile(game + "/RDR2.exe", "game"));
        QVERIFY(writeFile(game + "/lml/mods.xml", "<Mods/>"));
        QVERIFY(writeFile(package + "/lml/MyMod/install.xml", "<Install/>"));
        QVERIFY(writeFile(package + "/lml/MyMod/content.ydr", "asset"));
        QVERIFY(writeFile(package + "/" + replacePath, "landing"));
        QVERIFY(writeFile(package + "/NA/map.ydr", "map"));

        auto database = makeDatabase(root);
        QVERIFY(database);
        ModController controller(*database);
        controller.setGamePath(game);
        QSignalSpy inspected(&controller, &ModController::packageInspected);
        controller.inspectPackageAsync(package);
        QVERIFY(inspected.wait(5000));
        QSignalSpy completed(&controller, &ModController::importFinished);
        controller.importPackage(package, "MIXED", "Bundle");
        QVERIFY(completed.wait(5000));
        const auto importResult = completed.takeFirst();
        QVERIFY2(importResult.at(0).toBool(), qPrintable(importResult.at(1).toString()));
        const QVariantMap mod = controller.mods().constFirst().toMap();
        const QString modKey = mod.value("key").toString();
        QVERIFY(mod.value("bundleLabel").toString().contains(QStringLiteral("1 direct LML file")));
        bool hasDirect = false;
        for (const QVariant& item : mod.value("components").toList()) {
            const QVariantMap component = item.toMap();
            if (component.value("type").toString() == QStringLiteral("REPLACE") &&
                component.value("path").toString() == replacePath) {
                hasDirect = true;
                QVERIFY(component.value("canToggle").toBool());
                QCOMPARE(component.value("state").toString(), QStringLiteral("enabled"));
            }
        }
        QVERIFY(hasDirect);

        QVERIFY(controller.setModEnabled(modKey, false));
        QVERIFY(QFileInfo::exists(game + "/" + replacePath + ".disabled"));
        QVERIFY(!QFileInfo::exists(game + "/" + replacePath));
        QFile xml(game + "/lml/mods.xml");
        QVERIFY(xml.open(QIODevice::ReadOnly));
        QDomDocument document;
        QVERIFY(document.setContent(&xml));
        QCOMPARE(document.elementsByTagName("Enabled").at(0).toElement().text(),
                 QStringLiteral("false"));
        QVERIFY(QFileInfo::exists(game + "/NA/map.ydr"));
        // Windows blocks QSaveFile's rename while mods.xml is open.
        xml.close();

        QVERIFY(controller.setModEnabled(modKey, true));
        QVERIFY(QFileInfo::exists(game + "/" + replacePath));
        QVERIFY(!QFileInfo::exists(game + "/" + replacePath + ".disabled"));
        QFile restoredXml(game + "/lml/mods.xml");
        QVERIFY(restoredXml.open(QIODevice::ReadOnly));
        QDomDocument restoredDocument;
        QVERIFY(restoredDocument.setContent(&restoredXml));
        QCOMPARE(restoredDocument.elementsByTagName("Enabled").at(0).toElement().text(),
                 QStringLiteral("true"));
        // Windows blocks QSaveFile's rename while mods.xml is open.
        restoredXml.close();

        QSignalSpy deleted(&controller, &ModController::deleteFinished);
        QVERIFY(controller.deleteMod(modKey, {}));
        QVERIFY(deleted.wait(5000));
        QVERIFY2(deleted.takeFirst().at(0).toBool(), qPrintable(controller.error()));
        QVERIFY(!QFileInfo::exists(game + "/" + replacePath));
        QVERIFY(!QFileInfo::exists(game + "/lml/MyMod"));
        QVERIFY(!QFileInfo::exists(game + "/NA"));
    }

    void importedMetadataMigratesDirectLmlMembers() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString game = root.filePath("game");
        AppDatabase database(root.filePath("satchel.sqlite"));
        QVERIFY(database.open());
        const QString replacePath = QStringLiteral(
            "lml/replace/update/x64/patch/textures/ui/ui_startup_textures/landing_page.ytd");
        QVERIFY(writeFile(game + "/RDR2.exe", "game"));
        QVERIFY(writeFile(game + "/lml/mods.xml",
                          "<Mods><Mod folder=\"MyMod\"><Enabled>false</Enabled></Mod></Mods>"));
        QVERIFY(writeFile(game + "/lml/MyMod/install.xml", "<Install/>"));
        QVERIFY(writeFile(game + "/" + replacePath, "landing"));
        const QVariantMap imported{
            {"key", "MIXED:LML:lml/mymod|ROOT:na"},
            {"name", "Legacy Bundle"},
            {"stem", "Legacy Bundle"},
            {"type", "Mixed"},
            {"enabled", false},
            {"state", "mixed"},
            {"components",
             QVariantList{
                 QVariantMap{{"key", "LML:lml/mymod"},
                             {"type", "LML"},
                             {"path", "lml/MyMod"},
                             {"enabled", false},
                             {"state", "disabled"},
                             {"canToggle", true},
                             {"toggleHint", QString{}}},
                 QVariantMap{{"key", "ROOT:na"},
                             {"type", "ROOT"},
                             {"path", "NA"},
                             {"enabled", true},
                             {"state", "enabled"},
                             {"canToggle", false},
                             {"toggleHint", QStringLiteral("Game-root folders have no "
                                                           "enable or disable switch.")}}}},
            {"members", QStringList{"lml/MyMod/install.xml", replacePath, "NA/map.ydr"}},
            {"canToggle", false}};
        QVERIFY(ModCatalogStore(database).save(game, "now", {}, {}, {}, {imported}));

        ModController controller(database);
        controller.setGamePath(game);
        QCOMPARE(controller.mods().size(), 1);
        const QVariantList components =
            controller.mods().constFirst().toMap().value("components").toList();
        QCOMPARE(components.size(), 3);
        bool migrated = false;
        for (const QVariant& item : components) {
            const QVariantMap component = item.toMap();
            if (component.value("type").toString() == QStringLiteral("REPLACE") &&
                component.value("path").toString() == replacePath) {
                migrated = true;
                QVERIFY(component.value("canToggle").toBool());
                QCOMPARE(component.value("state").toString(), QStringLiteral("enabled"));
            }
        }
        QVERIFY(migrated);
    }

    void deletionServiceRemovesMixedDirectLmlFile() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString replacePath = QStringLiteral(
            "lml/replace/update/x64/patch/textures/ui/ui_startup_textures/landing_page.ytd");
        QVERIFY(writeFile(root.filePath("lml/MyMod/install.xml"), "<Install/>"));
        QVERIFY(writeFile(root.filePath("lml/mods.xml"),
                          "<Mods><Mod folder=\"MyMod\"><Enabled>true</Enabled></Mod></Mods>"));
        QVERIFY(writeFile(root.filePath(replacePath), "landing"));
        const QVariantList components{QVariantMap{{"key", "LML:lml/mymod"},
                                                  {"type", "LML"},
                                                  {"path", "lml/MyMod"},
                                                  {"enabled", true},
                                                  {"state", "enabled"},
                                                  {"canToggle", true}},
                                      QVariantMap{{"key", "REPLACE:" + replacePath},
                                                  {"type", "REPLACE"},
                                                  {"path", replacePath},
                                                  {"enabled", true},
                                                  {"state", "enabled"},
                                                  {"canToggle", true}}};
        const QVariantMap mod{{"key", "MIXED:direct"}, {"components", components}};
        const auto result =
            ModDeletionService::remove(root.path(), QStringLiteral("Mixed"), replacePath, {}, mod,
                                       QStringLiteral("MIXED:direct"));
        QVERIFY2(result.success, qPrintable(result.error));
        QVERIFY(result.targetRemoved);
        QVERIFY(!QFileInfo::exists(root.filePath(replacePath)));
        QVERIFY(!QFileInfo::exists(root.filePath("lml/MyMod")));
        QFile xml(root.filePath("lml/mods.xml"));
        QVERIFY(xml.open(QIODevice::ReadOnly));
        QDomDocument document;
        QVERIFY(document.setContent(&xml));
        QCOMPARE(document.elementsByTagName("Mod").size(), 0);
    }

    void wrappedPackageAutoUnwrapsSingleFolder() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString game = root.filePath("game");
        const QString packageRoot = root.filePath("package");
        const QString wrapper = packageRoot + "/UNDEAD NIGHTMARE II - ORIGINS";
        QVERIFY(writeFile(game + "/RDR2.exe", "game"));
        QVERIFY(writeFile(game + "/lml/mods.xml", "<Mods/>"));
        QVERIFY(writeFile(wrapper + "/lml/replace/update/x.ytd", "replace"));
        QVERIFY(writeFile(wrapper + "/lml/Undead Nightmare II/install.xml", "<Install/>"));
        QVERIFY(writeFile(wrapper + "/lml/Undead Nightmare II/Scripts/UNII.asi", "plugin"));
        QVERIFY(writeFile(wrapper + "/NA/data.xml", "na"));

        auto database = makeDatabase(root);
        QVERIFY(database);
        ModController controller(*database);
        controller.setGamePath(game);
        QSignalSpy inspected(&controller, &ModController::packageInspected);
        controller.inspectPackageAsync(packageRoot);
        QVERIFY(inspected.wait(5000));
        const QVariantMap preview = inspected.takeFirst().at(0).toMap();
        QVERIFY2(preview.value("error").toString().isEmpty(),
                 qPrintable(preview.value("error").toString()));
        QCOMPARE(preview.value("suggestedTarget").toString(), QStringLiteral("MIXED"));
        QCOMPARE(preview.value("selectedFolder").toString(),
                 QStringLiteral("UNDEAD NIGHTMARE II - ORIGINS"));
        QVERIFY(preview.value("files").toStringList().contains(QStringLiteral("NA/data.xml")));
        QVERIFY(preview.value("sourceFiles")
                    .toStringList()
                    .contains(QStringLiteral("UNDEAD NIGHTMARE II - ORIGINS/NA/data.xml")));

        QSignalSpy completed(&controller, &ModController::importFinished);
        controller.importPackage(packageRoot, "MIXED", "Undead Nightmare II - Origins");
        QVERIFY(completed.wait(5000));
        const auto result = completed.takeFirst();
        QVERIFY2(result.at(0).toBool(), qPrintable(result.at(1).toString()));
        QCOMPARE(readFile(game + "/NA/data.xml"), QByteArray("na"));
        QCOMPARE(readFile(game + "/lml/replace/update/x.ytd"), QByteArray("replace"));
        QCOMPARE(readFile(game + "/lml/Undead Nightmare II/install.xml"), QByteArray("<Install/>"));
        QFile xml(game + "/lml/mods.xml");
        QVERIFY(xml.open(QIODevice::ReadOnly));
        QDomDocument document;
        QVERIFY(document.setContent(&xml));
        const QDomNodeList entries = document.elementsByTagName("Mod");
        QCOMPARE(entries.size(), 1);
        QCOMPARE(entries.at(0).toElement().attribute("folder"),
                 QStringLiteral("Undead Nightmare II"));
    }

    void fomodGuidedInstallResolvesSelectionsAndConditionals() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString game = root.filePath("game");
        const QString source = root.filePath("package");
        QVERIFY(writeFile(game + "/RDR2.exe", "game"));
        QVERIFY(writeFile(game + "/lml/mods.xml", "<Mods/>"));
        QVERIFY(writeFile(source + "/core/sample.asi", "plugin"));
        QVERIFY(writeFile(source + "/core/lml/SampleMod/install.xml", "<Install/>"));
        QVERIFY(writeFile(source + "/blue/texture.ydr", "blue"));
        QVERIFY(writeFile(source + "/red/texture.ydr", "red"));
        QVERIFY(writeFile(source + "/extra_blue.ini", "[Extra]\n"));
        QVERIFY(writeFile(source + "/opt.asi", "optional"));
        QVERIFY(writeFile(source + "/combo.txt", "combo"));
        QVERIFY(writeFile(source + "/fomod/blue.png", "png"));
        QVERIFY(writeFile(source + "/fomod/moduleconfig.xml",
                          R"(<config>
  <moduleName>Sample FOMOD</moduleName>
  <moduleDependencies operator="And">
    <fileDependency file="lml/mods.xml" state="Active"/>
  </moduleDependencies>
  <requiredInstallFiles>
    <file source="core/sample.asi"/>
    <folder source="core/lml" destination="lml"/>
  </requiredInstallFiles>
  <installSteps order="Explicit">
    <installStep name="Variant">
      <optionalFileGroups order="Explicit">
        <group name="Variant" type="SelectExactlyOne">
          <plugins order="Explicit">
            <plugin name="Blue">
              <description>Blue variant</description>
              <image path="fomod/blue.png"/>
              <files><folder source="blue"/></files>
              <conditionFlags><flag name="variant">blue</flag></conditionFlags>
              <typeDescriptor><type name="Recommended"/></typeDescriptor>
            </plugin>
            <plugin name="Red">
              <files><folder source="red"/></files>
              <typeDescriptor><type name="Optional"/></typeDescriptor>
            </plugin>
          </plugins>
        </group>
      </optionalFileGroups>
    </installStep>
    <installStep name="Extras">
      <visible><flagDependency flag="variant" value="blue"/></visible>
      <optionalFileGroups order="Explicit">
        <group name="Extras" type="SelectAtLeastOne">
          <plugins order="Explicit">
            <plugin name="Extra Blue">
              <files><file source="extra_blue.ini" destination=""/></files>
              <conditionFlags><flag name="extra">yes</flag></conditionFlags>
              <typeDescriptor><type name="Optional"/></typeDescriptor>
            </plugin>
            <plugin name="Missing Dep">
              <dependencies operator="And">
                <fileDependency file="nope/missing.asi" state="Active"/>
              </dependencies>
              <files><file source="opt.asi"/></files>
              <typeDescriptor><type name="Optional"/></typeDescriptor>
            </plugin>
          </plugins>
        </group>
      </optionalFileGroups>
    </installStep>
  </installSteps>
  <conditionalFileInstalls>
    <patterns>
      <pattern>
        <dependencies operator="And">
          <flagDependency flag="variant" value="blue"/>
          <flagDependency flag="extra" value="yes"/>
        </dependencies>
        <files><file source="combo.txt" destination="combo/"/></files>
      </pattern>
    </patterns>
  </conditionalFileInstalls>
</config>)"));

        auto database = makeDatabase(root);
        QVERIFY(database);
        ModController controller(*database);
        controller.setGamePath(game);
        QSignalSpy inspected(&controller, &ModController::packageInspected);
        controller.inspectPackageAsync(source);
        QVERIFY(inspected.wait(5000));
        const QVariantMap inspection = inspected.takeFirst().at(0).toMap();
        QVERIFY2(inspection.value("error").toString().isEmpty(),
                 qPrintable(inspection.value("error").toString()));
        QCOMPARE(inspection.value("suggestedTarget").toString(), QStringLiteral("FOMOD"));
        QCOMPARE(inspection.value("suggestedName").toString(), QStringLiteral("Sample FOMOD"));
        QVERIFY(inspection.value("fomodError").toString().isEmpty());

        QVariantMap preview = controller.previewTarget("FOMOD", "Sample FOMOD");
        QVERIFY2(preview.value("error").toString().contains(QStringLiteral("Select at least one")),
                 qPrintable(preview.value("error").toString()));
        const QVariantMap fomod = preview.value("fomod").toMap();
        QVERIFY(fomod.value("moduleDependencyText").toString().isEmpty());
        const QVariantList steps = fomod.value("steps").toList();
        QCOMPARE(steps.size(), 2);
        const QVariantList extras =
            steps.at(1).toMap().value("groups").toList().at(0).toMap().value("plugins").toList();
        const QVariantMap missingDep = extras.at(1).toMap();
        QVERIFY(!missingDep.value("dependenciesMet").toBool());
        QVERIFY(missingDep.value("dependencyText")
                    .toString()
                    .contains(QStringLiteral("nope/missing.asi")));

        QVERIFY(controller.setFomodPluginSelected(1, 0, 0, true));
        preview = controller.previewTarget("FOMOD", "Sample FOMOD");
        QVERIFY2(preview.value("error").toString().isEmpty(),
                 qPrintable(preview.value("error").toString()));
        QHash<QString, QString> destinations;
        for (const QVariant& item : preview.value("resultFiles").toList())
            destinations.insert(item.toMap().value("sourcePath").toString(),
                                item.toMap().value("path").toString());
        const QStringList included = preview.value("includedFiles").toStringList();
        QCOMPARE(destinations.value(QStringLiteral("core/sample.asi")),
                 QStringLiteral("core/sample.asi"));
        QCOMPARE(destinations.value(QStringLiteral("core/lml/SampleMod/install.xml")),
                 QStringLiteral("lml/SampleMod/install.xml"));
        QCOMPARE(destinations.value(QStringLiteral("blue/texture.ydr")),
                 QStringLiteral("blue/texture.ydr"));
        QCOMPARE(destinations.value(QStringLiteral("combo.txt")),
                 QStringLiteral("combo/combo.txt"));
        QVERIFY(included.contains(QStringLiteral("extra_blue.ini")));
        QVERIFY(!included.contains(QStringLiteral("red/texture.ydr")));
        QVERIFY(!included.contains(QStringLiteral("fomod/moduleconfig.xml")));

        QSignalSpy completed(&controller, &ModController::importFinished);
        controller.importPackage(source, "FOMOD", "Sample FOMOD");
        QVERIFY(completed.wait(5000));
        const auto result = completed.takeFirst();
        QVERIFY2(result.at(0).toBool(), qPrintable(result.at(1).toString()));
        QCOMPARE(readFile(game + "/core/sample.asi"), QByteArray("plugin"));
        QCOMPARE(readFile(game + "/lml/SampleMod/install.xml"), QByteArray("<Install/>"));
        QCOMPARE(readFile(game + "/blue/texture.ydr"), QByteArray("blue"));
        QCOMPARE(readFile(game + "/extra_blue.ini"), QByteArray("[Extra]\n"));
        QCOMPARE(readFile(game + "/combo/combo.txt"), QByteArray("combo"));
        QVERIFY(!QFileInfo::exists(game + "/red/texture.ydr"));
        QFile xml(game + "/lml/mods.xml");
        QVERIFY(xml.open(QIODevice::ReadOnly));
        QDomDocument document;
        QVERIFY(document.setContent(&xml));
        QCOMPARE(document.elementsByTagName("Mod").at(0).toElement().attribute("folder"),
                 QStringLiteral("SampleMod"));
    }

    void fomodDetectionSupportsWrapperAndRootLayouts() {
        const QString config = QStringLiteral(
            "<config><moduleName>Wrapped FOMOD</moduleName>"
            "<requiredInstallFiles><file source=\"core.asi\"/></requiredInstallFiles></config>");

        {
            QTemporaryDir root;
            QVERIFY(root.isValid());
            const QString source = root.filePath("package");
            QVERIFY(writeFile(source + "/Wrapper/fomod/moduleconfig.xml", config.toUtf8()));
            QVERIFY(writeFile(source + "/Wrapper/core.asi", "plugin"));
            const auto inspection = ModPackageService::inspect(source, root.filePath("stage"));
            QVERIFY2(inspection.preview.value("error").toString().isEmpty(),
                     qPrintable(inspection.preview.value("error").toString()));
            QCOMPARE(inspection.preview.value("suggestedTarget").toString(),
                     QStringLiteral("FOMOD"));
            QCOMPARE(inspection.preview.value("suggestedName").toString(),
                     QStringLiteral("Wrapped FOMOD"));

            ModPackageService service;
            QVERIFY(!service.beginInspection().isEmpty());
            service.acceptInspection(inspection);
            QVERIFY(service.hasFomod());
            const QVariantMap preview =
                service.previewTarget(root.path(), "FOMOD", "Wrapped FOMOD");
            QVERIFY2(preview.value("error").toString().isEmpty(),
                     qPrintable(preview.value("error").toString()));
            QVERIFY(
                preview.value("includedFiles").toStringList().contains(QStringLiteral("core.asi")));
            bool foundDestination = false;
            for (const QVariant& item : preview.value("resultFiles").toList()) {
                if (item.toMap().value("sourcePath").toString() == QStringLiteral("core.asi")) {
                    foundDestination = true;
                    QCOMPARE(item.toMap().value("path").toString(), QStringLiteral("core.asi"));
                }
            }
            QVERIFY(foundDestination);
        }

        {
            QTemporaryDir root;
            QVERIFY(root.isValid());
            const QString source = root.filePath("package");
            QVERIFY(writeFile(source + "/moduleconfig.xml", config.toUtf8()));
            QVERIFY(writeFile(source + "/core.asi", "plugin"));
            const auto inspection = ModPackageService::inspect(source, root.filePath("stage"));
            QCOMPARE(inspection.preview.value("suggestedTarget").toString(),
                     QStringLiteral("FOMOD"));
        }
    }

    void malformedFomodFallsBackToManualReview() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString source = root.filePath("package");
        const QString stage = root.filePath("stage");
        QVERIFY(writeFile(source + "/sample.asi", "plugin"));
        QVERIFY(writeFile(source + "/fomod/moduleconfig.xml",
                          "<config><moduleName>Broken</moduleName>"));
        const auto inspection = ModPackageService::inspect(source, stage);
        QVERIFY(!inspection.preview.value("fomodError").toString().isEmpty());
        QVERIFY(!inspection.fomodModule.has_value());
        QCOMPARE(inspection.preview.value("suggestedTarget").toString(), QStringLiteral("ASI"));
    }

    void packageServiceAllowsManualMixedWithoutAsiOrLml() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString game = root.filePath("game");
        const QString source = root.filePath("package");
        const QString stage = root.filePath("stage");
        QVERIFY(writeFile(source + "/sample.asi", "plugin"));
        const auto inspection = ModPackageService::inspect(source, stage);
        QVERIFY2(inspection.preview.value("error").toString().isEmpty(),
                 qPrintable(inspection.preview.value("error").toString()));

        ModPackageService service;
        QVERIFY(!service.beginInspection().isEmpty());
        service.acceptInspection(inspection);
        const QVariantMap preview = service.previewTarget(game, "MIXED", "Manual Mixed");
        QVERIFY2(preview.value("error").toString().isEmpty(),
                 qPrintable(preview.value("error").toString()));

        const auto result = ModPackageService::install({game,
                                                        stage,
                                                        QStringLiteral("MIXED"),
                                                        QStringLiteral("Manual Mixed"),
                                                        QStringLiteral("sample.zip"),
                                                        root.filePath("backup"),
                                                        false,
                                                        QString{},
                                                        {},
                                                        QStringList{QStringLiteral("sample.asi")},
                                                        {}});
        QVERIFY2(result.success, qPrintable(result.error));
        QCOMPARE(readFile(game + "/sample.asi"), QByteArray("plugin"));
    }

    void packageServiceDefaultsAndEditsIncludedFiles() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString source = root.filePath("package");
        const QString stage = root.filePath("stage");
        QVERIFY(writeFile(source + "/plugin.asi", "plugin"));
        QVERIFY(writeFile(source + "/settings.ini", "[Mod]\n"));
        QVERIFY(writeFile(source + "/session.log", "log"));
        QVERIFY(writeFile(source + "/README.md", "instructions"));
        QVERIFY(writeFile(source + "/notes.txt", "notes"));
        QVERIFY(writeFile(source + "/manual.pdf", "manual"));
        QVERIFY(writeFile(source + "/_PLACE ON GAME ROOT", "placeholder"));
        QVERIFY(writeFile(source + "/config/settings.txt", "[Config]\n"));
        QVERIFY(writeFile(source + "/config/example", "extensionless config"));
        QVERIFY(writeFile(source + "/config/guide.pdf", "nested manual"));
        QVERIFY(writeFile(source + "/lml/Example/content.ydr", "asset"));

        const auto inspection = ModPackageService::inspect(source, stage);
        QVERIFY2(inspection.preview.value("error").toString().isEmpty(),
                 qPrintable(inspection.preview.value("error").toString()));
        ModPackageService service;
        QVERIFY(!service.beginInspection().isEmpty());
        service.acceptInspection(inspection);

        QSet<QString> defaultIncluded;
        for (const QString& file : service.includedPackageFiles())
            defaultIncluded.insert(file);
        const QSet<QString> expectedIncluded{
            QStringLiteral("plugin.asi"),
            QStringLiteral("settings.ini"),
            QStringLiteral("session.log"),
            QStringLiteral("config/settings.txt"),
            QStringLiteral("config/example"),
            QStringLiteral("lml/Example/content.ydr")};
        QCOMPARE(defaultIncluded, expectedIncluded);
        QVERIFY(service.setPackageFileIncluded(QStringLiteral("README.md"), true));
        QVERIFY(service.setPackageFileIncluded(QStringLiteral("settings.ini"), false));
        QVERIFY(!service.setPackageFileIncluded(QStringLiteral("../outside.txt"), true));

        const QVariantMap preview = service.previewTarget(root.path(), "ASI", "Example");
        QVERIFY(preview.value("error").toString().isEmpty());
        const QStringList included = preview.value("includedFiles").toStringList();
        QVERIFY(included.contains(QStringLiteral("README.md")));
        QVERIFY(!included.contains(QStringLiteral("settings.ini")));
        const QVariantList destinations = preview.value("resultFiles").toList();
        QVERIFY(std::any_of(destinations.cbegin(), destinations.cend(), [](const QVariant& item) {
            return item.toMap().value("sourcePath").toString() == QStringLiteral("README.md");
        }));
    }

    void installStoresManualNexusLink() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString game = root.filePath("game");
        const QString source = root.filePath("package");
        const QString stage = root.filePath("stage");
        QVERIFY(writeFile(source + "/sample.asi", "plugin"));
        const auto inspection = ModPackageService::inspect(source, stage);
        QVERIFY2(inspection.preview.value("error").toString().isEmpty(),
                 qPrintable(inspection.preview.value("error").toString()));

        const auto result = ModPackageService::install(
            {game,
             stage,
             QStringLiteral("ASI"),
             QStringLiteral("Sample"),
             QStringLiteral("sample.zip"),
             root.filePath("backup"),
             false,
             QString{},
             {},
             QStringList{QStringLiteral("sample.asi")},
             QVariantMap{
                 {"nexusLinkModId", "555"},
                 {"nexusLinkUrl", "https://www.nexusmods.com/reddeadredemption2/mods/555"}}});
        QVERIFY2(result.success, qPrintable(result.error));
        const QVariantMap nexus = result.mod.value("nexus").toMap();
        QCOMPARE(nexus.value("modId").toString(), QStringLiteral("555"));
        QCOMPARE(nexus.value("sourceUrl").toString(),
                 QStringLiteral("https://www.nexusmods.com/reddeadredemption2/mods/555"));
        QVERIFY(!nexus.contains("nexusLinkModId"));
    }

    void previewTargetCacheTracksInclusionAndName() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString source = root.filePath("package");
        const QString stage = root.filePath("stage");
        QVERIFY(writeFile(source + "/mod.asi", "plugin"));
        QVERIFY(writeFile(source + "/settings.ini", "[Mod]\n"));
        const auto inspection = ModPackageService::inspect(source, stage);
        QVERIFY2(inspection.preview.value("error").toString().isEmpty(),
                 qPrintable(inspection.preview.value("error").toString()));

        ModPackageService service;
        QVERIFY(!service.beginInspection().isEmpty());
        service.acceptInspection(inspection);
        const QVariantMap first = service.previewTarget(root.path(), "ASI", "Example");
        QCOMPARE(first.value("includedCount").toInt(), 2);
        // The name does not affect ASI destinations, so the preview is reused.
        const QVariantMap renamed = service.previewTarget(root.path(), "ASI", "Different Name");
        QCOMPARE(renamed, first);

        QVERIFY(service.setPackageFileIncluded(QStringLiteral("settings.ini"), false));
        const QVariantMap toggled = service.previewTarget(root.path(), "ASI", "Different Name");
        QCOMPARE(toggled.value("includedCount").toInt(), 1);

        // For LML the name is part of the destination, so it must not be cached away.
        const QVariantMap alpha = service.previewTarget(root.path(), "LML", "Alpha");
        const QVariantMap beta = service.previewTarget(root.path(), "LML", "Beta");
        QVERIFY(alpha != beta);
        bool alphaFound = false;
        bool betaFound = false;
        for (const QVariant& item : alpha.value("resultFiles").toList())
            alphaFound |=
                item.toMap().value("path").toString().contains(QStringLiteral("lml/Alpha/"));
        for (const QVariant& item : beta.value("resultFiles").toList())
            betaFound |=
                item.toMap().value("path").toString().contains(QStringLiteral("lml/Beta/"));
        QVERIFY(alphaFound);
        QVERIFY(betaFound);
    }

    void deletionServiceRejectsUnsafeTarget() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto result = ModDeletionService::remove(
            root.path(), QStringLiteral("ASI"), QStringLiteral("../outside.asi"), {},
            QVariantMap{{"key", "ASI:outside.asi"}}, QStringLiteral("ASI:outside.asi"));
        QVERIFY(!result.success);
        QVERIFY(!result.changed);
        QVERIFY(result.error.contains(QStringLiteral("not safe")));
    }

    void deletionServiceRemovesAsi() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QVERIFY(writeFile(root.filePath("sample.asi"), "plugin"));
        const auto result = ModDeletionService::remove(
            root.path(), QStringLiteral("ASI"), QStringLiteral("sample.asi"), {},
            QVariantMap{{"key", "ASI:sample.asi"}}, QStringLiteral("ASI:sample.asi"));
        QVERIFY2(result.success, qPrintable(result.error));
        QVERIFY(result.targetRemoved);
        QVERIFY(!QFileInfo::exists(root.filePath("sample.asi")));
    }

    void deletionServiceRemovesMixedModAndRegistration() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QVERIFY(writeFile(root.filePath("sample.asi"), "plugin"));
        QVERIFY(writeFile(root.filePath("lml/MyMod/content.ydr"), "asset"));
        QVERIFY(writeFile(root.filePath("lml/mods.xml"),
                          "<Mods><Mod folder=\"MyMod\"><Enabled>true</Enabled></Mod></Mods>"));
        const QVariantList components{QVariantMap{{"type", "ASI"}, {"path", "sample.asi"}},
                                      QVariantMap{{"type", "LML"}, {"path", "lml/MyMod"}}};
        const auto result = ModDeletionService::remove(
            root.path(), QStringLiteral("Mixed"), QStringLiteral("sample.asi"), {},
            QVariantMap{{"key", "MIXED:sample"}, {"components", components}},
            QStringLiteral("MIXED:sample"));
        QVERIFY2(result.success, qPrintable(result.error));
        QVERIFY(!QFileInfo::exists(root.filePath("sample.asi")));
        QVERIFY(!QFileInfo::exists(root.filePath("lml/MyMod")));
        QFile xml(root.filePath("lml/mods.xml"));
        QVERIFY(xml.open(QIODevice::ReadOnly));
        QDomDocument document;
        QVERIFY(document.setContent(&xml));
        QCOMPARE(document.elementsByTagName("Mod").size(), 0);
    }

    void multiplePackageConfigsRemainInferred() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        qputenv("XDG_DATA_HOME", root.path().toUtf8());
        const QString game = root.filePath("game");
        const QString package = root.filePath("package");
        QVERIFY(writeFile(game + "/RDR2.exe", "game"));
        QVERIFY(writeFile(package + "/mod.asi", "plugin"));
        QVERIFY(writeFile(package + "/first.ini", "first"));
        QVERIFY(writeFile(package + "/second.ini", "second"));
        auto database = makeDatabase(root);
        QVERIFY(database);
        ModController controller(*database);
        controller.setGamePath(game);
        QSignalSpy inspected(&controller, &ModController::packageInspected);
        controller.inspectPackageAsync(package);
        QVERIFY(inspected.wait(5000));
        QSignalSpy completed(&controller, &ModController::importFinished);
        controller.importPackage(package, "ASI", "mod");
        QVERIFY(completed.wait(5000));
        QVERIFY(completed.takeFirst().at(0).toBool());
        QCOMPARE(controller.mods().constFirst().toMap().value("iniSource").toString(),
                 QStringLiteral("inferred"));
    }

    void archiveInspectionAndInstallAreAsynchronous() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        qputenv("XDG_DATA_HOME", root.path().toUtf8());
        const QString game = root.filePath("game");
        QVERIFY(writeFile(game + "/RDR2.exe", "game"));
        const QString archive = root.filePath("sample.zip");
        QVERIFY(writeZip(archive));

        auto database = makeDatabase(root);
        QVERIFY(database);
        ModController controller(*database);
        controller.setGamePath(game);
        QSignalSpy inspected(&controller, &ModController::packageInspected);
        controller.inspectPackageAsync(archive);
        QVERIFY(controller.inspecting());
        QVERIFY(inspected.wait(5000));
        const QVariantMap preview = inspected.takeFirst().at(0).toMap();
        QVERIFY2(preview.value("error").toString().isEmpty(),
                 qPrintable(preview.value("error").toString()));
        QCOMPARE(preview.value("suggestedTarget").toString(), QStringLiteral("ASI"));

        QSignalSpy completed(&controller, &ModController::importFinished);
        controller.importPackage(archive, "ASI", "sample");
        QVERIFY(completed.wait(5000));
        const auto result = completed.takeFirst();
        QVERIFY2(result.at(0).toBool(), "The archive installation failed.");
        QVERIFY(result.at(2).toString().isEmpty());
        QCOMPARE(readFile(game + "/BountyExpansion.asi"), QByteArray("plugin!"));
        QCOMPARE(readFile(game + "/BountyExpansion/settings.ini"), QByteArray("[Bounty]\n"));
        QVERIFY(!QFileInfo::exists(game + "/Readme.txt"));
    }

    void folderImportPreservesGroupingAndPersists() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        qputenv("XDG_DATA_HOME", root.path().toUtf8());
        const QString game = root.filePath("game");
        const QString package = root.filePath("Cool Mod");
        QVERIFY(writeFile(game + "/RDR2.exe", "game"));
        QVERIFY(writeFile(game + "/CoolMod.asi", "old plugin"));
        QVERIFY(writeFile(package + "/CoolMod.asi", "plugin"));
        QVERIFY(writeFile(package + "/config/settings.ini", "[Mod]\nEnabled=true\n"));

        auto database = makeDatabase(root);
        QVERIFY(database);
        ModController controller(*database);
        controller.setGamePath(game);
        QSignalSpy inspected(&controller, &ModController::packageInspected);
        controller.inspectPackageAsync(package);
        QVERIFY(inspected.wait(5000));
        QVariantMap preview = inspected.takeFirst().at(0).toMap();
        QVERIFY2(preview.value("error").toString().isEmpty(),
                 qPrintable(preview.value("error").toString()));
        QCOMPARE(preview.value("suggestedTarget").toString(), QStringLiteral("ASI"));
        preview = controller.previewTarget("ASI", "Cool Mod");
        QVERIFY(preview.value("error").toString().isEmpty());
        QCOMPARE(preview.value("conflicts").toList().size(), 1);

        QSignalSpy completed(&controller, &ModController::importFinished);
        controller.importPackage(package, "ASI", "Cool Mod");
        QVERIFY(completed.wait(5000));
        const auto result = completed.takeFirst();
        QVERIFY2(result.at(0).toBool(), qPrintable(result.at(1).toString()));
        QVERIFY(!result.at(2).toString().isEmpty());
        QCOMPARE(readFile(result.at(2).toString() + "/CoolMod.asi"), QByteArray("old plugin"));
        QCOMPARE(readFile(game + "/CoolMod.asi"), QByteArray("plugin"));
        QCOMPARE(readFile(game + "/config/settings.ini"), QByteArray("[Mod]\nEnabled=true\n"));
        QCOMPARE(controller.mods().size(), 1);
        const QVariantMap imported = controller.mods().constFirst().toMap();
        QCOMPARE(imported.value("name").toString(), QStringLiteral("Cool Mod"));
        QCOMPARE(imported.value("type").toString(), QStringLiteral("ASI"));
        QCOMPARE(imported.value("components").toList().size(), 1);
        QCOMPARE(imported.value("iniPath").toString(), QStringLiteral("config/settings.ini"));
        QVERIFY(imported.value("imported").toBool());
        QCOMPARE(imported.value("iniSource").toString(), QStringLiteral("package"));

        ModController restored(*database);
        restored.setGamePath(game);
        QCOMPARE(restored.mods().size(), 1);
        QCOMPARE(restored.mods().constFirst().toMap().value("iniPath").toString(),
                 QStringLiteral("config/settings.ini"));
        QVERIFY(restored.mods().constFirst().toMap().value("imported").toBool());
        QCOMPARE(restored.mods().constFirst().toMap().value("iniSource").toString(),
                 QStringLiteral("package"));
    }

    void lmlImportRegistersEnabledEntry() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        qputenv("XDG_DATA_HOME", root.path().toUtf8());
        const QString game = root.filePath("game");
        const QString package = root.filePath("Horse Mod");
        QVERIFY(writeFile(game + "/RDR2.exe", "game"));
        QVERIFY(writeFile(game + "/lml/mods.xml", "<Mods/>"));
        QVERIFY(writeFile(package + "/lml/Horse Mod/install.xml", "<Install/>"));
        QVERIFY(writeFile(package + "/lml/Horse Mod/stream/horse.ydr", "asset"));

        auto database = makeDatabase(root);
        QVERIFY(database);
        ModController controller(*database);
        controller.setGamePath(game);
        const QVariantMap preview = controller.inspectPackage(package, "", "Horse Mod");
        QCOMPARE(preview.value("suggestedTarget").toString(), QStringLiteral("LML"));
        QVERIFY(controller.inspectPackage(package, "LML", "Horse Mod")
                    .value("error")
                    .toString()
                    .isEmpty());
        QSignalSpy completed(&controller, &ModController::importFinished);
        controller.importPackage(package, "LML", "Horse Mod");
        QVERIFY(completed.wait(5000));
        const auto result = completed.takeFirst();
        QVERIFY2(result.at(0).toBool(), qPrintable(result.at(1).toString()));
        QCOMPARE(readFile(result.at(2).toString() + "/lml/mods.xml"), QByteArray("<Mods/>"));
        QCOMPARE(readFile(game + "/lml/Horse Mod/stream/horse.ydr"), QByteArray("asset"));
        QFile xml(game + "/lml/mods.xml");
        QVERIFY(xml.open(QIODevice::ReadOnly));
        QDomDocument document;
        QVERIFY(document.setContent(&xml));
        const QDomElement entry = document.elementsByTagName("Mod").at(0).toElement();
        QCOMPARE(entry.attribute("folder"), QStringLiteral("Horse Mod"));
        QCOMPARE(entry.firstChildElement("Enabled").text(), QStringLiteral("true"));
        QCOMPARE(controller.mods().size(), 1);
        QVERIFY(controller.mods().constFirst().toMap().value("canToggle").toBool());
    }

    void pluginImportsAppliesUpdatesAndReverts() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        qputenv("XDG_DATA_HOME", root.filePath("data").toUtf8());
        const QString game = root.filePath("game");
        const QString package = root.filePath("plugin-package");
        QVERIFY(writeFile(game + "/RDR2.exe", "game"));
        QVERIFY(writeFile(game + "/lml/mods.xml",
                          "<Mods><Mod folder=\"Base\"><Enabled>true</Enabled></Mod></Mods>"));
        QVERIFY(writeFile(game + "/lml/Base/install.xml", "<Install/>"));
        QVERIFY(writeFile(game + "/lml/Base/replace.ydr", "old"));
        QVERIFY(writeFile(package + "/texture/new.ytd", "new-texture"));
        QVERIFY(writeFile(package + "/texture/extra.bin", "extra"));
        QVERIFY(writeFile(package + "/replace.ydr", "new-replace"));
        QVERIFY(writeFile(package + "/conflict.bin", "conflict"));
        QVERIFY(writeFile(package + "/readme.md", "docs"));

        auto database = makeDatabase(root);
        QVERIFY(database);
        ModController controller(*database);
        controller.setGamePath(game);
        QSignalSpy scanned(&controller, &ModController::scanResultChanged);
        controller.scanAsync(game);
        QVERIFY(scanned.wait(5000));
        const QVariantMap baseMod =
            controller.mods().isEmpty() ? QVariantMap{} : controller.mods().constFirst().toMap();
        QCOMPARE(baseMod.value("type").toString(), QStringLiteral("LML"));
        const QString targetKey = baseMod.value("key").toString();
        QVERIFY(!targetKey.isEmpty());
        QCOMPARE(baseMod.value("pluginTargetRoot").toString(), QStringLiteral("lml/Base"));

        QSignalSpy inspected(&controller, &ModController::packageInspected);
        controller.inspectPackageAsync(package);
        QVERIFY(inspected.wait(5000));
        const QVariantMap preview = controller.previewTarget("PLUGIN", "Map Pack");
        QVERIFY2(preview.value("error").toString().isEmpty(),
                 qPrintable(preview.value("error").toString()));
        const QStringList included = preview.value("includedFiles").toStringList();
        QVERIFY(included.contains(QStringLiteral("texture/new.ytd")));
        QVERIFY(!included.contains(QStringLiteral("readme.md")));

        QSignalSpy completed(&controller, &ModController::importFinished);
        controller.importPackage(package, "PLUGIN", "Map Pack");
        QVERIFY(completed.wait(5000));
        const auto importResult = completed.takeFirst();
        QVERIFY2(importResult.at(0).toBool(), qPrintable(importResult.at(1).toString()));
        QCOMPARE(importResult.at(1).toString(), QStringLiteral("Plugin added."));
        QVERIFY(!QFileInfo::exists(game + "/lml/Base/textures/new.ytd"));
        QCOMPARE(readFile(game + "/lml/Base/replace.ydr"), QByteArray("old"));

        QVariantMap plugin;
        for (const QVariant& value : controller.mods()) {
            const QVariantMap mod = value.toMap();
            if (mod.value("type").toString() == QStringLiteral("Plugin")) {
                plugin = mod;
                break;
            }
        }
        QVERIFY(!plugin.isEmpty());
        const QString pluginKey = plugin.value("key").toString();
        QCOMPARE(pluginKey, QStringLiteral("PLUGIN:map pack"));
        const QString payloadPath = plugin.value("payloadPath").toString();
        QVERIFY(QFileInfo::exists(payloadPath + "/texture/new.ytd"));
        QVERIFY(controller.mods().constFirst().toMap().value("pluginTargetRoot").toString() ==
                QStringLiteral("lml/Base"));

        QVERIFY(controller.setPluginTargets(pluginKey, QStringList{targetKey}));
        QVERIFY(controller.addPluginMapping(pluginKey, "texture/", "textures"));
        QVERIFY(controller.addPluginMapping(pluginKey, "replace.ydr", "replace.ydr"));
        QVERIFY(controller.applyPluginMappings(pluginKey));
        QCOMPARE(readFile(game + "/lml/Base/textures/new.ytd"), QByteArray("new-texture"));
        QCOMPARE(readFile(game + "/lml/Base/textures/extra.bin"), QByteArray("extra"));
        QCOMPARE(readFile(game + "/lml/Base/replace.ydr"), QByteArray("new-replace"));

        QVariantMap appliedPlugin;
        QVariantMap appliedTarget;
        for (const QVariant& value : controller.mods()) {
            const QVariantMap mod = value.toMap();
            if (mod.value("key").toString() == pluginKey)
                appliedPlugin = mod;
            if (mod.value("key").toString() == targetKey)
                appliedTarget = mod;
        }
        QCOMPARE(appliedPlugin.value("pluginApplied")
                     .toMap()
                     .value(targetKey)
                     .toMap()
                     .value("status")
                     .toString(),
                 QStringLiteral("applied"));
        QCOMPARE(appliedTarget.value("modifiedByPlugins").toList().size(), 1);

        QVERIFY(writeFile(game + "/lml/Base/existing.bin", "keep"));
        QVERIFY(controller.addPluginMapping(pluginKey, "conflict.bin", "existing.bin"));
        QVERIFY2(controller.applyPluginMappings(pluginKey), qPrintable(controller.error()));
        QCOMPARE(readFile(game + "/lml/Base/existing.bin"), QByteArray("conflict"));
        QCOMPARE(readFile(game + "/lml/Base/textures/new.ytd"), QByteArray("new-texture"));
        QCOMPARE(readFile(game + "/lml/Base/replace.ydr"), QByteArray("new-replace"));

        // Updating the package keeps mappings/targets, migrates backups, and re-applies.
        const QString updatedPackage = root.filePath("plugin-update");
        QVERIFY(writeFile(updatedPackage + "/texture/new.ytd", "updated-texture"));
        QVERIFY(writeFile(updatedPackage + "/texture/extra.bin", "extra"));
        QVERIFY(writeFile(updatedPackage + "/replace.ydr", "updated-replace"));
        QVERIFY(writeFile(updatedPackage + "/conflict.bin", "conflict-updated"));
        QSignalSpy updateInspected(&controller, &ModController::packageInspected);
        controller.inspectPackageAsync(updatedPackage);
        QVERIFY(updateInspected.wait(5000));
        QSignalSpy updateCompleted(&controller, &ModController::importFinished);
        controller.importPackage(updatedPackage, "PLUGIN", "Map Pack");
        QVERIFY(updateCompleted.wait(5000));
        const auto updateResult = updateCompleted.takeFirst();
        QVERIFY2(updateResult.at(0).toBool(), qPrintable(updateResult.at(1).toString()));
        QVERIFY(updateResult.at(1).toString().contains(QStringLiteral("updated")));

        QVariantMap updatedPlugin;
        for (const QVariant& value : controller.mods()) {
            const QVariantMap mod = value.toMap();
            if (mod.value("key").toString() == pluginKey) {
                updatedPlugin = mod;
                break;
            }
        }
        QCOMPARE(updatedPlugin.value("pluginMappings").toList().size(), 3);
        QCOMPARE(updatedPlugin.value("pluginTargets").toStringList(), QStringList{targetKey});
        QCOMPARE(updatedPlugin.value("pluginApplied")
                     .toMap()
                     .value(targetKey)
                     .toMap()
                     .value("status")
                     .toString(),
                 QStringLiteral("applied"));
        QVERIFY(
            QFileInfo::exists(updatedPlugin.value("payloadPath").toString() + "/texture/new.ytd"));
        QCOMPARE(readFile(game + "/lml/Base/textures/new.ytd"), QByteArray("updated-texture"));
        QCOMPARE(readFile(game + "/lml/Base/replace.ydr"), QByteArray("updated-replace"));
        QCOMPARE(readFile(game + "/lml/Base/existing.bin"), QByteArray("conflict-updated"));

        QVERIFY2(controller.revertPluginTarget(pluginKey, targetKey),
                 qPrintable(controller.error()));
        QVERIFY(!QFileInfo::exists(game + "/lml/Base/textures/new.ytd"));
        QVERIFY(!QFileInfo::exists(game + "/lml/Base/textures/extra.bin"));
        QVERIFY(!QFileInfo::exists(game + "/lml/Base/textures"));
        QCOMPARE(readFile(game + "/lml/Base/replace.ydr"), QByteArray("old"));
        QCOMPARE(readFile(game + "/lml/Base/existing.bin"), QByteArray("keep"));

        QVariantMap finalPlugin;
        for (const QVariant& value : controller.mods()) {
            const QVariantMap mod = value.toMap();
            if (mod.value("key").toString() == pluginKey) {
                finalPlugin = mod;
                break;
            }
        }
        QVERIFY(finalPlugin.value("pluginApplied").toMap().isEmpty());
        const QString finalPluginRoot = finalPlugin.value("pluginRoot").toString();
        QSignalSpy deleted(&controller, &ModController::deleteFinished);
        QVERIFY(controller.deleteMod(pluginKey, {}));
        QVERIFY(deleted.wait(5000));
        const auto deleteResult = deleted.takeFirst();
        QVERIFY2(deleteResult.at(0).toBool(), qPrintable(deleteResult.at(1).toString()));
        QVERIFY(!QFileInfo::exists(finalPluginRoot));
    }

    void pluginInstallCanSelectTargetsAndMapImmediately() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        qputenv("XDG_DATA_HOME", root.filePath("data").toUtf8());
        const QString game = root.filePath("game");
        const QString package = root.filePath("plugin-package");
        QVERIFY(writeFile(game + "/RDR2.exe", "game"));
        QVERIFY(writeFile(game + "/lml/mods.xml",
                          "<Mods><Mod folder=\"Alpha\"><Enabled>true</Enabled></Mod>"
                          "<Mod folder=\"Beta\"><Enabled>true</Enabled></Mod></Mods>"));
        QVERIFY(writeFile(game + "/lml/Alpha/install.xml", "<Install/>"));
        QVERIFY(writeFile(game + "/lml/Alpha/replace.ydr", "alpha-old"));
        QVERIFY(writeFile(game + "/lml/Beta/install.xml", "<Install/>"));
        QVERIFY(writeFile(game + "/lml/Beta/replace.ydr", "beta-old"));
        QVERIFY(writeFile(package + "/shared.ytd", "shared"));
        QVERIFY(writeFile(package + "/replace.ydr", "replacement"));

        auto database = makeDatabase(root);
        QVERIFY(database);
        ModController controller(*database);
        controller.setGamePath(game);
        QSignalSpy scanned(&controller, &ModController::scanResultChanged);
        controller.scanAsync(game);
        QVERIFY(scanned.wait(5000));
        QString alphaKey;
        QString betaKey;
        for (const QVariant& value : controller.mods()) {
            const QVariantMap mod = value.toMap();
            if (mod.value("name").toString() == QStringLiteral("Alpha"))
                alphaKey = mod.value("key").toString();
            if (mod.value("name").toString() == QStringLiteral("Beta"))
                betaKey = mod.value("key").toString();
        }
        QVERIFY(!alphaKey.isEmpty());
        QVERIFY(!betaKey.isEmpty());

        QSignalSpy inspected(&controller, &ModController::packageInspected);
        controller.inspectPackageAsync(package);
        QVERIFY(inspected.wait(5000));
        QSignalSpy imported(&controller, &ModController::importFinished);
        const QVariantMap metadata{
            {"pluginTargets", QStringList{alphaKey, betaKey}},
            {"pluginMappings",
             QVariantList{QVariantMap{{"source", "shared.ytd"}, {"destination", "shared.ytd"}},
                          QVariantMap{{"source", "replace.ydr"}, {"destination", "replace.ydr"}}}}};
        controller.importPackage(package, "PLUGIN", "Split Pack", metadata);
        QVERIFY(imported.wait(5000));
        const auto importResult = imported.takeFirst();
        QVERIFY2(importResult.at(0).toBool(), qPrintable(importResult.at(1).toString()));
        QVERIFY(importResult.at(1).toString().contains(QStringLiteral("2 targets")));
        QCOMPARE(readFile(game + "/lml/Alpha/shared.ytd"), QByteArray("shared"));
        QCOMPARE(readFile(game + "/lml/Beta/shared.ytd"), QByteArray("shared"));
        QCOMPARE(readFile(game + "/lml/Alpha/replace.ydr"), QByteArray("replacement"));
        QCOMPARE(readFile(game + "/lml/Beta/replace.ydr"), QByteArray("replacement"));
        for (const QVariant& value : controller.mods()) {
            const QVariantMap mod = value.toMap();
            if (mod.value("key").toString() == alphaKey || mod.value("key").toString() == betaKey)
                QCOMPARE(mod.value("modifiedByPlugins").toList().size(), 1);
        }
        const QString pluginKey = QStringLiteral("PLUGIN:split pack");
        QVERIFY(controller.revertPluginTarget(pluginKey, alphaKey));
        QVERIFY(controller.revertPluginTarget(pluginKey, betaKey));
        QCOMPARE(readFile(game + "/lml/Alpha/replace.ydr"), QByteArray("alpha-old"));
        QCOMPARE(readFile(game + "/lml/Beta/replace.ydr"), QByteArray("beta-old"));
        QVERIFY(!QFileInfo::exists(game + "/lml/Alpha/shared.ytd"));
        QVERIFY(!QFileInfo::exists(game + "/lml/Beta/shared.ytd"));
    }

    void pluginAppliedStateBlocksUnsafeDeletion() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        qputenv("XDG_DATA_HOME", root.filePath("data").toUtf8());
        const QString game = root.filePath("game");
        const QString package = root.filePath("plugin-package");
        QVERIFY(writeFile(game + "/RDR2.exe", "game"));
        QVERIFY(writeFile(game + "/lml/mods.xml",
                          "<Mods><Mod folder=\"Base\"><Enabled>true</Enabled></Mod></Mods>"));
        QVERIFY(writeFile(game + "/lml/Base/install.xml", "<Install/>"));
        QVERIFY(writeFile(package + "/new.ytd", "texture"));

        auto database = makeDatabase(root);
        QVERIFY(database);
        ModController controller(*database);
        controller.setGamePath(game);
        QSignalSpy scanned(&controller, &ModController::scanResultChanged);
        controller.scanAsync(game);
        QVERIFY(scanned.wait(5000));
        const QString targetKey = controller.mods().constFirst().toMap().value("key").toString();

        QSignalSpy inspected(&controller, &ModController::packageInspected);
        controller.inspectPackageAsync(package);
        QVERIFY(inspected.wait(5000));
        QSignalSpy imported(&controller, &ModController::importFinished);
        controller.importPackage(package, "PLUGIN", "Blocker");
        QVERIFY(imported.wait(5000));
        QVERIFY(imported.takeFirst().at(0).toBool());
        const QString pluginKey = QStringLiteral("PLUGIN:blocker");
        QVERIFY(controller.setPluginTargets(pluginKey, QStringList{targetKey}));
        QVERIFY(controller.addPluginMapping(pluginKey, "new.ytd", "new.ytd"));
        QVERIFY(controller.applyPluginMappings(pluginKey));

        QVERIFY(!controller.deleteMod(pluginKey, {}));
        QVERIFY(controller.error().contains(QStringLiteral("Revert")));
        QVERIFY(!controller.deleteMod(targetKey, {}));
        QVERIFY(controller.error().contains(QStringLiteral("applied")));
        QVERIFY(controller.revertPluginTarget(pluginKey, targetKey));
        QVERIFY(controller.deleteMod(pluginKey, {}));
    }

    void deletionServiceRemovesRootFolderComponent() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QVERIFY(writeFile(root.filePath("sample.asi"), "plugin"));
        QVERIFY(writeFile(root.filePath("lml/MyMod/content.ydr"), "asset"));
        QVERIFY(writeFile(root.filePath("NA/map.ydr"), "map"));
        QVERIFY(writeFile(root.filePath("NA/data.meta"), "meta"));
        QVERIFY(writeFile(root.filePath("lml/mods.xml"),
                          "<Mods><Mod folder=\"MyMod\"><Enabled>true</Enabled></Mod></Mods>"));
        const QVariantList components{
            QVariantMap{{"key", "ASI:sample.asi"}, {"type", "ASI"}, {"path", "sample.asi"}},
            QVariantMap{{"key", "LML:lml/mymod"}, {"type", "LML"}, {"path", "lml/MyMod"}},
            QVariantMap{{"key", "ROOT:na"}, {"type", "ROOT"}, {"path", "NA"}}};
        const QVariantMap mod{{"key", "MIXED:sample"}, {"components", components}};

        const auto result = ModDeletionService::remove(root.path(), QStringLiteral("Mixed"),
                                                       QStringLiteral("sample.asi"), {}, mod,
                                                       QStringLiteral("MIXED:sample"));
        QVERIFY2(result.success, qPrintable(result.error));
        QVERIFY(result.targetRemoved);
        QVERIFY(!QFileInfo::exists(root.filePath("sample.asi")));
        QVERIFY(!QFileInfo::exists(root.filePath("lml/MyMod")));
        QVERIFY(!QFileInfo::exists(root.filePath("NA/map.ydr")));
        QVERIFY(!QFileInfo::exists(root.filePath("NA/data.meta")));
        QVERIFY(!QFileInfo::exists(root.filePath("NA")));
        QVERIFY(result.removedFolders.contains(QStringLiteral("NA")));
        QFile xml(root.filePath("lml/mods.xml"));
        QVERIFY(xml.open(QIODevice::ReadOnly));
        QDomDocument document;
        QVERIFY(document.setContent(&xml));
        QCOMPARE(document.elementsByTagName("Mod").size(), 0);
    }
};

QTEST_GUILESS_MAIN(ModControllerTests)
#include "ModControllerTests.moc"
