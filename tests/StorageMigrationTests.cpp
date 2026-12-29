#include <QtTest>

#include "../src/app/dependencies/DependencyScanStore.h"
#include "../src/app/mods/ModCatalogStore.h"
#include "../src/app/nexus/DownloadLibraryStore.h"
#include "../src/app/storage/AppDatabase.h"
#include "../src/app/storage/LegacyIniMigration.h"

#include "FakeSecretStore.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QSet>
#include <QSettings>
#include <QSqlQuery>
#include <QTemporaryDir>

namespace {
QByteArray jsonBytes(const QVariant& value) {
    return QJsonDocument::fromVariant(value).toJson(QJsonDocument::Compact);
}

QString presetKey(const QString& gamePath) {
    const QByteArray hash = QCryptographicHash::hash(gamePath.toUtf8(), QCryptographicHash::Sha256);
    return QStringLiteral("Mods/presets/") + QString::fromLatin1(hash.toHex());
}
} // namespace

class StorageMigrationTests final : public QObject {
    Q_OBJECT

  private slots:
    void schemaOpensIdempotentlyWithWal() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString path = root.filePath("nested/satchel.sqlite");
        {
            AppDatabase db(path);
            QString error;
            QVERIFY2(db.open(&error), qPrintable(error));
            QSqlQuery query(db.database());
            QVERIFY(query.exec(QStringLiteral("PRAGMA user_version")));
            QVERIFY(query.next());
            QCOMPARE(query.value(0).toInt(), 1);
            QVERIFY(query.exec(QStringLiteral("PRAGMA journal_mode")));
            QVERIFY(query.next());
            QCOMPARE(query.value(0).toString().toLower(), QStringLiteral("wal"));
        }
        {
            AppDatabase db(path);
            QVERIFY(db.open());
            QSqlQuery query(db.database());
            QVERIFY(
                query.exec(QStringLiteral("SELECT name FROM sqlite_master WHERE type='table'")));
            QSet<QString> tables;
            while (query.next())
                tables.insert(query.value(0).toString());
            QVERIFY(tables.contains(QStringLiteral("mods")));
            QVERIFY(tables.contains(QStringLiteral("mod_components")));
            QVERIFY(tables.contains(QStringLiteral("mod_members")));
            QVERIFY(tables.contains(QStringLiteral("presets")));
            QVERIFY(tables.contains(QStringLiteral("dependency_scans")));
            QVERIFY(tables.contains(QStringLiteral("download_entries")));
        }
    }

    void legacyIniMigratesDataAndKeepsPreferences() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString iniPath = root.filePath("satchel.ini");
        const QString dbPath = root.filePath("satchel.sqlite");
        const QString gamePath = root.filePath("RDR2");

        const QVariantList mods{
            QVariantMap{{"key", "ASI:seasons.asi"},
                        {"name", "Seasons"},
                        {"stem", "Seasons"},
                        {"type", "ASI"},
                        {"path", "Seasons.asi"},
                        {"enabled", true},
                        {"state", "enabled"},
                        {"canToggle", true},
                        {"components", QVariantList{QVariantMap{{"key", "ASI:seasons.asi"},
                                                                {"type", "ASI"},
                                                                {"path", "Seasons.asi"},
                                                                {"enabled", true},
                                                                {"state", "enabled"},
                                                                {"canToggle", true}}}}},
            QVariantMap{{"key", "LML:lml/fur"},
                        {"name", "Fur Fix"},
                        {"stem", "fur"},
                        {"type", "LML"},
                        {"path", "lml/Fur"},
                        {"enabled", false},
                        {"state", "disabled"},
                        {"canToggle", true},
                        {"members", QStringList{"lml/Fur/a_c_bear_01.ydr"}},
                        {"components", QVariantList{QVariantMap{{"key", "LML:lml/fur"},
                                                                {"type", "LML"},
                                                                {"path", "lml/Fur"},
                                                                {"enabled", false},
                                                                {"state", "disabled"},
                                                                {"canToggle", true}}}}}};
        const QVariantMap cache{
            {"scanVersion", 3},
            {"scannedAt", "2026-12-01T10:00:00"},
            {"mods", mods},
            {"files", QVariantList{QVariantMap{{"path", "Seasons.ini"}, {"kind", "ini"}}}}};
        const QVariantMap overrides{{"ASI:seasons.asi", QVariantMap{{"name", "Seasons Renamed"}}}};
        const QVariantList imported{
            QVariantMap{{"key", "Plugin:myplugin"}, {"name", "My Plugin"}, {"type", "Plugin"}},
            QVariantMap{{"key", "Plugin:myplugin"},
                        {"name", "My Plugin Updated"},
                        {"type", "Plugin"}}};
        const QVariantMap snapshot{{"[\"ASI:seasons.asi\",\"ASI:seasons.asi\"]", true}};
        const QVariantList presets{
            QVariantMap{{"id", "1"},
                        {"name", "Winter"},
                        {"items", QVariantList{QVariantMap{{"modKey", "ASI:seasons.asi"},
                                                           {"componentKey", "ASI:seasons.asi"}}}}}};
        const QVariantList library{QVariantMap{{"id", "entry-1"},
                                               {"path", "Mod.zip"},
                                               {"fileName", "Mod.zip"},
                                               {"modId", "123"},
                                               {"fileId", "456"},
                                               {"state", "downloaded"},
                                               {"purpose", "mod"},
                                               {"scriptHook", false}}};
        const QVariantMap scan{{"scannedAt", "2026-12-01T10:00:00"},
                               {"optiscaler", true},
                               {"optiscalerEvidence", QStringList{"OptiScaler.ini"}},
                               {"optiscalerVersion", "v0.9.5"},
                               {"lml", false},
                               {"lmlEvidence", QStringList{}},
                               {"scripthook", true},
                               {"scripthookEvidence", QStringList{"ScriptHookRDR2.dll"}},
                               {"dinput8Loader", false},
                               {"dinput8LoaderEvidence", QStringList{}}};

        {
            QSettings ini(iniPath, QSettings::IniFormat);
            ini.setValue(QStringLiteral("Game/path"), gamePath);
            ini.setValue(QStringLiteral("Game/setupComplete"), true);
            ini.setValue(QStringLiteral("Nexus/apiKey"), "secret");
            ini.setValue(QStringLiteral("Downloads/archiveCleanupMode"), "always");
            ini.setValue(QStringLiteral("Run/nonSteam/abc/use"), true);
            ini.setValue(QStringLiteral("Mods/gamePath"), gamePath);
            ini.setValue(QStringLiteral("Mods/cache"), QString::fromUtf8(jsonBytes(cache)));
            ini.setValue(QStringLiteral("Mods/overrides"), QString::fromUtf8(jsonBytes(overrides)));
            ini.setValue(QStringLiteral("Mods/imported"), QString::fromUtf8(jsonBytes(imported)));
            ini.setValue(QStringLiteral("Mods/safeModeGamePath"), gamePath);
            ini.setValue(QStringLiteral("Mods/safeModeSnapshot"),
                         QString::fromUtf8(jsonBytes(snapshot)));
            ini.setValue(presetKey(gamePath), QString::fromUtf8(jsonBytes(presets)));
            ini.setValue(QStringLiteral("Dependencies/gamePath"), gamePath);
            for (auto it = scan.cbegin(); it != scan.cend(); ++it)
                ini.setValue(QStringLiteral("Dependencies/") + it.key(), it.value());
            ini.setValue(QStringLiteral("Downloads/library"),
                         QString::fromUtf8(jsonBytes(library)));
            ini.sync();
            QCOMPARE(ini.status(), QSettings::NoError);
        }

        AppDatabase database(dbPath);
        QVERIFY(database.open());
        ModCatalogStore modStore(database);
        DependencyScanStore dependencyStore(database);
        DownloadLibraryStore downloadStore(database);
        FakeSecretStore secretStore;
        QString error;
        QVERIFY2(LegacyIniMigration::run(iniPath, database, modStore, dependencyStore,
                                         downloadStore, secretStore, &error),
                 qPrintable(error));
        QVERIFY(QFileInfo::exists(iniPath + QStringLiteral(".pre-sqlite.bak")));
        QCOMPARE(secretStore.values.value(SecretKeys::nexusApiKey()), QStringLiteral("secret"));

        {
            QSettings ini(iniPath, QSettings::IniFormat);
            QCOMPARE(ini.value(QStringLiteral("Game/path")).toString(), gamePath);
            QVERIFY(!ini.contains(QStringLiteral("Nexus/apiKey")));
            QCOMPARE(ini.value(QStringLiteral("Downloads/archiveCleanupMode")).toString(),
                     QStringLiteral("always"));
            QVERIFY(ini.value(QStringLiteral("Run/nonSteam/abc/use")).toBool());
            for (const QString& key : ini.allKeys()) {
                QVERIFY2(!key.startsWith(QStringLiteral("Mods/")) &&
                             !key.startsWith(QStringLiteral("Dependencies/")) &&
                             key != QStringLiteral("Downloads/library") &&
                             key != QStringLiteral("Nexus/apiKey"),
                         qPrintable(key));
            }
        }

        const ModCatalogStore::State state = modStore.load(gamePath);
        QVERIFY(state.hasScan);
        QCOMPARE(state.scannedAt, QStringLiteral("2026-12-01T10:00:00"));
        QCOMPARE(state.baseMods.size(), 2);
        QCOMPARE(state.files.size(), 1);
        QCOMPARE(state.overrides.value("ASI:seasons.asi").toMap().value("name").toString(),
                 QStringLiteral("Seasons Renamed"));
        QCOMPARE(state.importedMods.size(), 1);
        QCOMPARE(state.importedMods.constFirst().toMap().value("name").toString(),
                 QStringLiteral("My Plugin Updated"));
        QCOMPARE(modStore.loadPresets(gamePath).size(), 1);
        QCOMPARE(modStore.loadSafeModeSnapshot(gamePath), snapshot);
        QCOMPARE(modStore.matchingModKeys(gamePath, "bear_01"),
                 QStringList{QStringLiteral("LML:lml/fur")});
        QCOMPARE(dependencyStore.load(gamePath).value("optiscalerVersion").toString(),
                 QStringLiteral("v0.9.5"));
        QCOMPARE(dependencyStore.load(gamePath).value("optiscaler").toBool(), true);
        QCOMPARE(downloadStore.load().size(), 1);

        // Re-running migration on a clean ini must be a no-op and keep the data.
        QVERIFY(LegacyIniMigration::run(iniPath, database, modStore, dependencyStore, downloadStore,
                                        secretStore, &error));
        QCOMPARE(modStore.load(gamePath).baseMods.size(), 2);
    }

    void committedMigrationDoesNotOverwriteNewerData() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString iniPath = root.filePath("satchel.ini");
        const QString gamePath = root.filePath("RDR2");
        const QVariantMap cache{{"scanVersion", 3},
                                {"scannedAt", "2026-12-01T10:00:00"},
                                {"mods", QVariantList{QVariantMap{{"key", "ASI:stale.asi"},
                                                                  {"name", "Stale"},
                                                                  {"type", "ASI"},
                                                                  {"path", "Stale.asi"}}}},
                                {"files", QVariantList{}}};
        {
            QSettings ini(iniPath, QSettings::IniFormat);
            ini.setValue(QStringLiteral("Game/path"), gamePath);
            ini.setValue(QStringLiteral("Mods/gamePath"), gamePath);
            ini.setValue(QStringLiteral("Mods/cache"), QString::fromUtf8(jsonBytes(cache)));
            ini.sync();
        }
        AppDatabase database(root.filePath("satchel.sqlite"));
        QVERIFY(database.open());
        ModCatalogStore modStore(database);
        DependencyScanStore dependencyStore(database);
        DownloadLibraryStore downloadStore(database);
        FakeSecretStore secretStore;
        QVERIFY(LegacyIniMigration::run(iniPath, database, modStore, dependencyStore, downloadStore,
                                        secretStore));
        QCOMPARE(modStore.load(gamePath).baseMods.size(), 1);

        // A later rescan found no mods; a leftover legacy ini entry must not restore them.
        QVERIFY(modStore.save(gamePath, "later", {}, {}, {}, {}));
        {
            QSettings ini(iniPath, QSettings::IniFormat);
            ini.setValue(QStringLiteral("Mods/gamePath"), gamePath);
            ini.setValue(QStringLiteral("Mods/cache"), QString::fromUtf8(jsonBytes(cache)));
            ini.sync();
        }
        QVERIFY(LegacyIniMigration::run(iniPath, database, modStore, dependencyStore, downloadStore,
                                        secretStore));
        QCOMPARE(modStore.load(gamePath).baseMods.size(), 0);
        QSettings ini(iniPath, QSettings::IniFormat);
        for (const QString& key : ini.allKeys())
            QVERIFY2(!key.startsWith(QStringLiteral("Mods/")), qPrintable(key));
    }

    void matchingModKeysSupportsTextTypeStateAndGameIsolation() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        AppDatabase database(root.filePath("satchel.sqlite"));
        QVERIFY(database.open());
        ModCatalogStore store(database);
        const QString gameA = root.filePath("gameA");
        const QString gameB = root.filePath("gameB");

        const QVariantList mods{
            QVariantMap{{"key", "ASI:Alpha.asi"},
                        {"name", "Ålpha Mod"},
                        {"stem", "Alpha"},
                        {"type", "ASI"},
                        {"path", "Alpha.asi"},
                        {"enabled", true},
                        {"state", "enabled"},
                        {"components", QVariantList{QVariantMap{{"key", "ASI:alpha.asi"},
                                                                {"type", "ASI"},
                                                                {"path", "Alpha.asi"},
                                                                {"state", "enabled"}}}}},
            QVariantMap{{"key", "LML:lml/beta"},
                        {"name", "Beta"},
                        {"stem", "beta"},
                        {"type", "LML"},
                        {"path", "lml/Beta"},
                        {"enabled", false},
                        {"state", "disabled"},
                        {"members", QStringList{"lml/Beta/mystery_file.ydr"}},
                        {"components", QVariantList{QVariantMap{{"key", "LML:lml/beta"},
                                                                {"type", "LML"},
                                                                {"path", "lml/Beta"},
                                                                {"state", "disabled"}}}}},
            QVariantMap{{"key", "Plugin:Gamma"},
                        {"name", "Gamma"},
                        {"stem", "Gamma"},
                        {"type", "Plugin"},
                        {"path", "plugins/Gamma"},
                        {"enabled", true},
                        {"state", "enabled"}}};
        const QVariantMap overrides{{"ASI:Alpha.asi", QVariantMap{{"name", "Winter Ålpha Coat"}}}};
        QVERIFY(store.save(gameA, "now", mods, {}, overrides, {}));
        QVERIFY(store.save(gameB, "now", QVariantList{}, {}, {}, {}));

        QCOMPARE(store.matchingModKeys(gameA, QString{}, 0, 0).size(), 3);
        QCOMPARE(store.matchingModKeys(gameA, "ålpha", 0, 0),
                 QStringList{QStringLiteral("ASI:Alpha.asi")});
        QCOMPARE(store.matchingModKeys(gameA, "winter", 0, 0),
                 QStringList{QStringLiteral("ASI:Alpha.asi")});
        QCOMPARE(store.matchingModKeys(gameA, "MYSTERY_FILE", 0, 0),
                 QStringList{QStringLiteral("LML:lml/beta")});
        QCOMPARE(store.matchingModKeys(gameA, QString{}, 1, 0),
                 QStringList{QStringLiteral("ASI:Alpha.asi")});
        QCOMPARE(store.matchingModKeys(gameA, QString{}, 2, 0),
                 QStringList{QStringLiteral("LML:lml/beta")});
        QCOMPARE(store.matchingModKeys(gameA, QString{}, 3, 0),
                 QStringList{QStringLiteral("Plugin:Gamma")});
        QCOMPARE(store.matchingModKeys(gameA, QString{}, 0, 1),
                 QStringList{QStringLiteral("ASI:Alpha.asi")});
        QCOMPARE(store.matchingModKeys(gameA, QString{}, 0, 2),
                 QStringList{QStringLiteral("LML:lml/beta")});
        QVERIFY(store.matchingModKeys(gameB, {}, 0, 0).isEmpty());
    }

    void presetsAndSafeModeSnapshotAreGameScoped() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        AppDatabase database(root.filePath("satchel.sqlite"));
        QVERIFY(database.open());
        ModCatalogStore store(database);
        const QString gameA = root.filePath("gameA");
        const QString gameB = root.filePath("gameB");
        const QVariantList presets{QVariantMap{
            {"id", "p1"},
            {"name", "Preset 1"},
            {"items", QVariantList{QVariantMap{{"modKey", "ASI:a"}, {"componentKey", "ASI:a"}}}}}};
        const QVariantMap snapshot{{"key", true}};

        QVERIFY(store.savePresets(gameA, presets));
        QVERIFY(store.saveSafeModeSnapshot(gameA, snapshot));
        QCOMPARE(store.loadPresets(gameA), presets);
        QCOMPARE(store.loadSafeModeSnapshot(gameA), snapshot);
        QVERIFY(store.loadPresets(gameB).isEmpty());
        QVERIFY(store.loadSafeModeSnapshot(gameB).isEmpty());
        QVERIFY(store.saveSafeModeSnapshot(gameA, {}));
        QVERIFY(store.loadSafeModeSnapshot(gameA).isEmpty());
    }

    void migrationFailureLeavesLegacyIniIntact() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString iniPath = root.filePath("satchel.ini");
        QVERIFY(QFile(root.filePath("blocked")).open(QIODevice::WriteOnly));
        {
            QSettings ini(iniPath, QSettings::IniFormat);
            ini.setValue(QStringLiteral("Game/path"), QStringLiteral("/games/RDR2"));
            ini.setValue(QStringLiteral("Mods/gamePath"), QStringLiteral("/games/RDR2"));
            ini.sync();
        }
        AppDatabase database(root.filePath("blocked/satchel.sqlite"));
        QVERIFY(!database.open());
        ModCatalogStore modStore(database);
        DependencyScanStore dependencyStore(database);
        DownloadLibraryStore downloadStore(database);
        FakeSecretStore secretStore;
        QString error;
        QVERIFY(!LegacyIniMigration::run(iniPath, database, modStore, dependencyStore,
                                         downloadStore, secretStore, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!QFileInfo::exists(iniPath + QStringLiteral(".pre-sqlite.bak")));
        QSettings ini(iniPath, QSettings::IniFormat);
        QCOMPARE(ini.value(QStringLiteral("Mods/gamePath")).toString(),
                 QStringLiteral("/games/RDR2"));
    }

    void keychainFailureKeepsLegacyApiKeyInIni() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString iniPath = root.filePath("satchel.ini");
        {
            QSettings ini(iniPath, QSettings::IniFormat);
            ini.setValue(QStringLiteral("Game/path"), QStringLiteral("/games/RDR2"));
            ini.setValue(QStringLiteral("Nexus/apiKey"), QStringLiteral("secret"));
            ini.sync();
        }
        AppDatabase database(root.filePath("satchel.sqlite"));
        QVERIFY(database.open());
        ModCatalogStore modStore(database);
        DependencyScanStore dependencyStore(database);
        DownloadLibraryStore downloadStore(database);
        FakeSecretStore secretStore;
        secretStore.failWrites = true;
        QString error;
        QVERIFY(!LegacyIniMigration::run(iniPath, database, modStore, dependencyStore,
                                         downloadStore, secretStore, &error));
        QVERIFY(!error.isEmpty());
        QSettings ini(iniPath, QSettings::IniFormat);
        QCOMPARE(ini.value(QStringLiteral("Nexus/apiKey")).toString(), QStringLiteral("secret"));
        QVERIFY(secretStore.values.isEmpty());
    }
};

QTEST_GUILESS_MAIN(StorageMigrationTests)
#include "StorageMigrationTests.moc"
