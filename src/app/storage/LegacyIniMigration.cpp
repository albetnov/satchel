#include "LegacyIniMigration.h"

#include "../dependencies/DependencyScanStore.h"
#include "../mods/ModCatalogStore.h"
#include "../nexus/DownloadLibraryStore.h"
#include "AppDatabase.h"
#include "SecretStore.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QSqlError>
#include <QSqlQuery>
#include <utility>

namespace {
QString migratedMetaKey() { return QStringLiteral("legacy_ini_migrated"); }

bool isDataKey(const QString& key) {
    return key.startsWith(QStringLiteral("Mods/")) ||
           key.startsWith(QStringLiteral("Dependencies/")) ||
           key == QStringLiteral("Downloads/library");
}

bool isAlreadyMigrated(AppDatabase& database) {
    QSqlQuery query(database.database());
    if (!query.prepare(QStringLiteral("SELECT value FROM app_meta WHERE key = ?")))
        return false;
    query.addBindValue(migratedMetaKey());
    return query.exec() && query.next() && query.value(0).toString() == QStringLiteral("1");
}

bool markMigrated(AppDatabase& database) {
    QSqlQuery query(database.database());
    if (!query.prepare(
            QStringLiteral("INSERT OR REPLACE INTO app_meta (key, value) VALUES (?, '1')")))
        return false;
    query.addBindValue(migratedMetaKey());
    return query.exec();
}

bool stripKeys(QSettings& settings, const QString& settingsFilePath, const QStringList& keys,
               QString* error) {
    const QString backupPath = settingsFilePath + QStringLiteral(".pre-sqlite.bak");
    if (!QFileInfo::exists(backupPath) && !QFile::copy(settingsFilePath, backupPath)) {
        if (error)
            *error = QStringLiteral("Could not back up %1 before migrating it to SQLite.")
                         .arg(settingsFilePath);
        return false;
    }
    for (const QString& key : keys)
        settings.remove(key);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        if (error)
            *error = QStringLiteral("Legacy data was imported, but %1 could not be cleaned up.")
                         .arg(settingsFilePath);
        return false;
    }
    return true;
}

QVariantList readArray(const QString& json) {
    return QJsonDocument::fromJson(json.toUtf8()).array().toVariantList();
}

QString presetHashForGame(const QString& gamePath) {
    const QByteArray hash = QCryptographicHash::hash(gamePath.toUtf8(), QCryptographicHash::Sha256);
    return QString::fromLatin1(hash.toHex());
}

QString optionalPath(const QVariant& value) {
    const QString trimmed = QDir::fromNativeSeparators(value.toString().trimmed());
    return trimmed.isEmpty() ? QString{} : QDir::cleanPath(trimmed);
}
} // namespace

bool LegacyIniMigration::run(const QString& settingsFilePath, AppDatabase& database,
                             ModCatalogStore& modStore, DependencyScanStore& dependencyStore,
                             DownloadLibraryStore& downloadStore, SecretStore& secretStore,
                             QString* error) {
    if (error)
        error->clear();
    if (settingsFilePath.isEmpty() || !QFileInfo::exists(settingsFilePath))
        return true;
    if (!database.isOpen()) {
        if (error)
            *error = QStringLiteral("Satchel's data store is not open; legacy data was not moved.");
        return false;
    }

    QSettings settings(settingsFilePath, QSettings::IniFormat);
    QStringList dataKeys;
    for (const QString& key : settings.allKeys()) {
        if (isDataKey(key))
            dataKeys.append(key);
    }
    const QString legacyApiKey =
        settings.value(QStringLiteral("Nexus/apiKey")).toString().trimmed();
    if (dataKeys.isEmpty() && legacyApiKey.isEmpty())
        return true;

    QStringList keysToRemove;
    if (!dataKeys.isEmpty()) {
        // If a previous migration committed the import but failed to clean up the
        // ini, never overwrite newer database rows with the stale legacy values.
        if (isAlreadyMigrated(database)) {
            keysToRemove.append(dataKeys);
        } else {
            // Presets were keyed by a SHA-256 hash of the game path, so only the
            // currently configured game's presets can be attributed with certainty.
            const QString configuredGamePath =
                optionalPath(settings.value(QStringLiteral("Game/path")));
            const QString expectedPresetKey =
                QStringLiteral("Mods/presets/") + presetHashForGame(configuredGamePath);
            QVariantList legacyPresets;
            if (!configuredGamePath.isEmpty() && settings.contains(expectedPresetKey))
                legacyPresets = readArray(settings.value(expectedPresetKey).toString());

            const QString scanGamePath =
                optionalPath(settings.value(QStringLiteral("Dependencies/gamePath")));
            QVariantMap legacyScan;
            if (!scanGamePath.isEmpty()) {
                for (const QString& key : dataKeys) {
                    if (key.startsWith(QStringLiteral("Dependencies/")) &&
                        key != QStringLiteral("Dependencies/gamePath")) {
                        const QString field = key.mid(QStringLiteral("Dependencies/").size());
                        legacyScan.insert(field, settings.value(key));
                    }
                }
            }

            if (!database.beginTransaction()) {
                if (error)
                    *error = QStringLiteral("Could not start the SQLite migration: %1")
                                 .arg(database.lastError());
                return false;
            }

            const bool modCatalogImported = modStore.importLegacyCatalog(
                optionalPath(settings.value(QStringLiteral("Mods/gamePath"))),
                settings.value(QStringLiteral("Mods/cache")).toString(),
                settings.value(QStringLiteral("Mods/overrides")).toString(),
                settings.value(QStringLiteral("Mods/imported")).toString(),
                optionalPath(settings.value(QStringLiteral("Mods/safeModeGamePath"))),
                settings.value(QStringLiteral("Mods/safeModeSnapshot")).toString(), legacyPresets,
                configuredGamePath);
            const bool scanImported = scanGamePath.isEmpty() ||
                                      dependencyStore.importLegacyScan(scanGamePath, legacyScan);
            const bool libraryImported = downloadStore.importLegacyEntries(
                readArray(settings.value(QStringLiteral("Downloads/library")).toString()));

            if (!modCatalogImported || !scanImported || !libraryImported ||
                !markMigrated(database)) {
                database.rollbackTransaction();
                if (error)
                    *error = QStringLiteral("Could not import legacy data from %1 into %2.")
                                 .arg(settingsFilePath, database.filePath());
                return false;
            }
            if (!database.commitTransaction()) {
                if (error)
                    *error = QStringLiteral("Could not commit the SQLite migration: %1")
                                 .arg(database.lastError());
                return false;
            }
            keysToRemove.append(dataKeys);
        }
    }

    bool migrated = true;
    if (!legacyApiKey.isEmpty()) {
        QString keyError;
        if (secretStore.write(SecretKeys::nexusApiKey(), legacyApiKey, &keyError)) {
            keysToRemove.append(QStringLiteral("Nexus/apiKey"));
        } else {
            migrated = false;
            if (error)
                *error = QStringLiteral("Legacy data was imported, but the Nexus API key could "
                                        "not be moved to the OS keychain: %1")
                             .arg(keyError);
        }
    }

    if (!keysToRemove.isEmpty()) {
        QString stripError;
        if (!stripKeys(settings, settingsFilePath, keysToRemove, &stripError)) {
            if (error && error->isEmpty())
                *error = std::move(stripError);
            return false;
        }
    }
    return migrated;
}
