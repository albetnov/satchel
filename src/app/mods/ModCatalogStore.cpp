#include "ModCatalogStore.h"

#include "../storage/AppDatabase.h"
#include "ModComponents.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <algorithm>
#include <utility>

namespace {
QString jsonText(const QVariant& value) {
    return QString::fromUtf8(QJsonDocument::fromVariant(value).toJson(QJsonDocument::Compact));
}

QVariantMap readJsonMap(const QString& text) {
    return QJsonDocument::fromJson(text.toUtf8()).object().toVariantMap();
}

QVariantList readJsonArray(const QString& text) {
    return QJsonDocument::fromJson(text.toUtf8()).array().toVariantList();
}

QVariantList dedupeImportedMods(const QVariantList& importedMods) {
    QVariantList result;
    QHash<QString, qsizetype> indexByKey;
    for (const QVariant& value : importedMods) {
        const QVariantMap mod = value.toMap();
        const QString key = mod.value("key").toString();
        const auto existing = indexByKey.constFind(key);
        if (existing != indexByKey.cend()) {
            result[existing.value()] = mod;
        } else {
            indexByKey.insert(key, result.size());
            result.append(mod);
        }
    }
    return result;
}

QString searchTextFor(const QVariantMap& mod) {
    QStringList parts{QStringList{mod.value("name").toString(), mod.value("stem").toString(),
                                  mod.value("path").toString()}};
    for (const QVariant& component : mod.value("components").toList())
        parts.append(component.toMap().value("path").toString());
    for (const QVariant& member : mod.value("members").toList())
        parts.append(member.toString());
    return parts.join(QLatin1Char(' ')).toCaseFolded();
}

bool bindModRow(QSqlQuery& query, const QString& gamePath, const QVariantMap& mod,
                const QString& searchText) {
    query.addBindValue(gamePath);
    query.addBindValue(mod.value("key").toString());
    query.addBindValue(mod.value("name").toString());
    query.addBindValue(mod.value("stem").toString());
    query.addBindValue(mod.value("type").toString());
    query.addBindValue(mod.value("path").toString());
    query.addBindValue(mod.value("state").toString());
    query.addBindValue(mod.value("enabled").toBool() ? 1 : 0);
    query.addBindValue(mod.value("canToggle").toBool() ? 1 : 0);
    query.addBindValue(mod.value("toggleHint").toString());
    query.addBindValue(mod.value("ini").toBool() ? 1 : 0);
    query.addBindValue(mod.value("iniPath").toString());
    query.addBindValue(mod.value("log").toBool() ? 1 : 0);
    query.addBindValue(mod.value("logPath").toString());
    query.addBindValue(mod.value("imported").toBool() ? 1 : 0);
    query.addBindValue(mod.value("sourceName").toString());
    query.addBindValue(mod.value("bundleLabel").toString());
    query.addBindValue(searchText);
    query.addBindValue(jsonText(mod));
    return query.exec();
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool bindComponentRow(QSqlQuery& query, const QString& gamePath, const QString& modKey,
                      const QVariantMap& component) {
    query.addBindValue(gamePath);
    query.addBindValue(modKey);
    query.addBindValue(component.value("key").toString());
    query.addBindValue(component.value("type").toString());
    query.addBindValue(component.value("path").toString());
    query.addBindValue(component.value("state").toString());
    query.addBindValue(component.value("enabled").toBool() ? 1 : 0);
    query.addBindValue(component.value("canToggle").toBool() ? 1 : 0);
    query.addBindValue(component.value("toggleHint").toString());
    query.addBindValue(jsonText(component));
    return query.exec();
}

bool deleteCatalogRows(const QSqlDatabase& db, const QString& gamePath) {
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("DELETE FROM mod_components WHERE game_path = ?")))
        return false;
    query.addBindValue(gamePath);
    if (!query.exec())
        return false;
    if (!query.prepare(QStringLiteral("DELETE FROM mod_members WHERE game_path = ?")))
        return false;
    query.addBindValue(gamePath);
    if (!query.exec())
        return false;
    for (const QString& table :
         {QStringLiteral("mods"), QStringLiteral("mod_files"), QStringLiteral("mod_overrides"),
          QStringLiteral("imported_mods"), QStringLiteral("mod_scan_state")}) {
        if (!query.prepare(QStringLiteral("DELETE FROM ") + table +
                           QStringLiteral(" WHERE game_path = ?")))
            return false;
        query.addBindValue(gamePath);
        if (!query.exec())
            return false;
    }
    return true;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool writeCatalog(const QSqlDatabase& db, const QString& gamePath, const QString& scannedAt,
                  // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
                  const QVariantList& baseMods, const QVariantList& files,
                  const QVariantMap& overrides, const QVariantList& importedMods, QString* error) {
    if (!deleteCatalogRows(db, gamePath)) {
        if (error)
            *error = QStringLiteral("Could not replace cached mods: %1").arg(db.lastError().text());
        return false;
    }

    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral(
            "INSERT INTO mod_scan_state (game_path, scan_version, scanned_at) VALUES (?, 3, ?)"))) {
        if (error)
            *error = query.lastError().text();
        return false;
    }
    query.addBindValue(gamePath);
    query.addBindValue(scannedAt);
    if (!query.exec()) {
        if (error)
            *error = query.lastError().text();
        return false;
    }

    const QString modSql = QStringLiteral(R"(
        INSERT INTO mods (game_path, key, name, stem, type, path, state, enabled,
                          can_toggle, toggle_hint, ini, ini_path, log, log_path,
                          imported, source_name, bundle_label, search_text, payload_json)
        VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?))");
    const QString componentSql = QStringLiteral(R"(
        INSERT INTO mod_components (game_path, mod_key, key, type, path, state,
                                    enabled, can_toggle, toggle_hint, payload_json)
        VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?))");
    const QString memberSql =
        QStringLiteral("INSERT INTO mod_members (game_path, mod_key, path) VALUES (?, ?, ?)");

    for (const QVariant& value : baseMods) {
        const QVariantMap mod = value.toMap();
        const QString key = mod.value("key").toString();
        const QString customName =
            overrides.value(key).toMap().value(QStringLiteral("name")).toString().trimmed();
        QVariantMap searchable = mod;
        if (!customName.isEmpty())
            searchable.insert(QStringLiteral("name"), customName);
        if (!query.prepare(modSql) ||
            !bindModRow(query, gamePath, mod, searchTextFor(searchable))) {
            if (error)
                *error = query.lastError().text();
            return false;
        }
        for (const QVariant& component : mod.value("components").toList()) {
            if (!query.prepare(componentSql) ||
                !bindComponentRow(query, gamePath, key, component.toMap())) {
                if (error)
                    *error = query.lastError().text();
                return false;
            }
        }
        QSet<QString> members;
        for (const QVariant& member : mod.value("members").toList())
            members.insert(member.toString());
        for (const QString& member : std::as_const(members)) {
            if (!query.prepare(memberSql)) {
                if (error)
                    *error = query.lastError().text();
                return false;
            }
            query.addBindValue(gamePath);
            query.addBindValue(key);
            query.addBindValue(member);
            if (!query.exec()) {
                if (error)
                    *error = query.lastError().text();
                return false;
            }
        }
    }

    const QString fileSql =
        QStringLiteral("INSERT INTO mod_files (game_path, path, kind) VALUES (?, ?, ?)");
    for (const QVariant& value : files) {
        const QVariantMap file = value.toMap();
        if (!query.prepare(fileSql)) {
            if (error)
                *error = query.lastError().text();
            return false;
        }
        query.addBindValue(gamePath);
        query.addBindValue(file.value("path").toString());
        query.addBindValue(file.value("kind").toString());
        if (!query.exec()) {
            if (error)
                *error = query.lastError().text();
            return false;
        }
    }

    const QString overrideSql = QStringLiteral(
        "INSERT INTO mod_overrides (game_path, mod_key, payload_json) VALUES (?, ?, ?)");
    for (auto it = overrides.cbegin(); it != overrides.cend(); ++it) {
        if (!query.prepare(overrideSql)) {
            if (error)
                *error = query.lastError().text();
            return false;
        }
        query.addBindValue(gamePath);
        query.addBindValue(it.key());
        query.addBindValue(jsonText(it.value()));
        if (!query.exec()) {
            if (error)
                *error = query.lastError().text();
            return false;
        }
    }

    const QString importedSql = QStringLiteral(
        "INSERT INTO imported_mods (game_path, key, position, payload_json) VALUES (?, ?, ?, ?)");
    const QVariantList uniqueImportedMods = dedupeImportedMods(importedMods);
    for (qsizetype index = 0; index < uniqueImportedMods.size(); ++index) {
        const QVariantMap mod = uniqueImportedMods.at(index).toMap();
        if (!query.prepare(importedSql)) {
            if (error)
                *error = query.lastError().text();
            return false;
        }
        query.addBindValue(gamePath);
        query.addBindValue(mod.value("key").toString());
        query.addBindValue(static_cast<qint64>(index));
        query.addBindValue(jsonText(mod));
        if (!query.exec()) {
            if (error)
                *error = query.lastError().text();
            return false;
        }
    }
    return true;
}

bool writeOverridesAndImported(const QSqlDatabase& db, const QString& gamePath,
                               const QVariantMap& overrides, const QVariantList& importedMods) {
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("DELETE FROM mod_overrides WHERE game_path = ?")))
        return false;
    query.addBindValue(gamePath);
    if (!query.exec())
        return false;
    if (!query.prepare(QStringLiteral("DELETE FROM imported_mods WHERE game_path = ?")))
        return false;
    query.addBindValue(gamePath);
    if (!query.exec())
        return false;

    if (!query.prepare(QStringLiteral(
            "INSERT INTO mod_overrides (game_path, mod_key, payload_json) VALUES (?, ?, ?)")))
        return false;
    for (auto it = overrides.cbegin(); it != overrides.cend(); ++it) {
        query.addBindValue(gamePath);
        query.addBindValue(it.key());
        query.addBindValue(jsonText(it.value()));
        if (!query.exec())
            return false;
    }
    if (!query.prepare(QStringLiteral("INSERT INTO imported_mods (game_path, key, position, "
                                      "payload_json) VALUES (?, ?, ?, ?)")))
        return false;
    const QVariantList uniqueImportedMods = dedupeImportedMods(importedMods);
    for (qsizetype index = 0; index < uniqueImportedMods.size(); ++index) {
        const QVariantMap mod = uniqueImportedMods.at(index).toMap();
        query.addBindValue(gamePath);
        query.addBindValue(mod.value("key").toString());
        query.addBindValue(static_cast<qint64>(index));
        query.addBindValue(jsonText(mod));
        if (!query.exec())
            return false;
    }
    return true;
}

bool writePresets(const QSqlDatabase& db, const QString& gamePath, const QVariantList& presets) {
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("DELETE FROM presets WHERE game_path = ?")))
        return false;
    query.addBindValue(gamePath);
    if (!query.exec())
        return false;

    for (qsizetype index = 0; index < presets.size(); ++index) {
        const QVariantMap preset = presets.at(index).toMap();
        const QString id = preset.value("id").toString();
        if (!query.prepare(QStringLiteral(R"(
                INSERT INTO presets (game_path, id, name, position, payload_json)
                VALUES (?, ?, ?, ?, ?))")))
            return false;
        query.addBindValue(gamePath);
        query.addBindValue(id);
        query.addBindValue(preset.value("name").toString());
        query.addBindValue(static_cast<qint64>(index));
        query.addBindValue(jsonText(preset));
        if (!query.exec())
            return false;
        for (const QVariant& item : preset.value("items").toList()) {
            const QVariantMap entry = item.toMap();
            if (!query.prepare(QStringLiteral(R"(
                    INSERT OR IGNORE INTO preset_mods
                        (game_path, preset_id, mod_key, component_key)
                    VALUES (?, ?, ?, ?))")))
                return false;
            query.addBindValue(gamePath);
            query.addBindValue(id);
            query.addBindValue(entry.value("modKey").toString());
            query.addBindValue(entry.value("componentKey").toString());
            if (!query.exec())
                return false;
        }
    }
    return true;
}

bool writeSafeModeSnapshot(const QSqlDatabase& db, const QString& gamePath,
                           const QVariantMap& snapshot) {
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("DELETE FROM safe_mode_snapshots WHERE game_path = ?")))
        return false;
    query.addBindValue(gamePath);
    if (!query.exec())
        return false;
    if (snapshot.isEmpty())
        return true;
    if (!query.prepare(QStringLiteral(
            "INSERT INTO safe_mode_snapshots (game_path, payload_json) VALUES (?, ?)")))
        return false;
    query.addBindValue(gamePath);
    query.addBindValue(jsonText(snapshot));
    return query.exec();
}

void refreshMixedAggregate(QVariantMap& mod) {
    const QVariantList components = mod.value("components").toList();
    bool allEnabled = !components.isEmpty();
    bool allDisabled = !components.isEmpty();
    bool anyEnabled = false;
    bool anyDisabled = false;
    QStringList paths;
    for (const QVariant& item : components) {
        const QVariantMap component = item.toMap();
        const QString state = component.value("state").toString();
        allEnabled &= state == "enabled";
        allDisabled &= state == "disabled";
        anyEnabled |= state == "enabled";
        anyDisabled |= state == "disabled";
        paths.append(component.value("type").toString() + " · " +
                     component.value("path").toString());
    }
    mod.insert("type", QStringLiteral("Mixed"));
    mod.insert("enabled", allEnabled);
    mod.insert("state", allEnabled    ? QStringLiteral("enabled")
                        : allDisabled ? QStringLiteral("disabled")
                                      : QStringLiteral("mixed"));
    mod.insert("path", paths.join(QStringLiteral("  |  ")));
    mod.insert("hasEnabledComponent", anyEnabled);
    mod.insert("hasDisabledComponent", anyDisabled);
    mod.insert("canToggle", false);
}
} // namespace

ModCatalogStore::ModCatalogStore(AppDatabase& database) : m_database(database) {}

ModCatalogStore::State ModCatalogStore::load(const QString& gamePath) const {
    State state;
    const QSqlDatabase db = m_database.database();
    QSqlQuery query(db);

    if (query.prepare(QStringLiteral(
            "SELECT mod_key, payload_json FROM mod_overrides WHERE game_path = ?"))) {
        query.addBindValue(gamePath);
        if (query.exec()) {
            while (query.next())
                state.overrides.insert(query.value(0).toString(),
                                       readJsonMap(query.value(1).toString()));
        }
    }

    if (query.prepare(QStringLiteral("SELECT payload_json FROM imported_mods WHERE game_path = ? "
                                     "ORDER BY position, rowid"))) {
        query.addBindValue(gamePath);
        if (query.exec()) {
            while (query.next())
                state.importedMods.append(readJsonMap(query.value(0).toString()));
        }
    }

    if (!query.prepare(QStringLiteral(
            "SELECT scan_version, scanned_at FROM mod_scan_state WHERE game_path = ?")))
        return state;
    query.addBindValue(gamePath);
    if (!query.exec() || !query.next() || query.value(0).toInt() != 3)
        return state;
    state.hasScan = true;
    state.scannedAt = query.value(1).toString();

    if (query.prepare(
            QStringLiteral("SELECT payload_json FROM mods WHERE game_path = ? ORDER BY rowid"))) {
        query.addBindValue(gamePath);
        if (query.exec()) {
            while (query.next())
                state.baseMods.append(readJsonMap(query.value(0).toString()));
        }
    }
    if (query.prepare(QStringLiteral(
            "SELECT path, kind FROM mod_files WHERE game_path = ? ORDER BY rowid"))) {
        query.addBindValue(gamePath);
        if (query.exec()) {
            while (query.next())
                state.files.append(
                    QVariantMap{{QStringLiteral("path"), query.value(0).toString()},
                                {QStringLiteral("kind"), query.value(1).toString()}});
        }
    }
    return state;
}

bool ModCatalogStore::hasSavedScan(const QString& gamePath) const {
    QSqlQuery query(m_database.database());
    if (!query.prepare(QStringLiteral(
            "SELECT 1 FROM mod_scan_state WHERE game_path = ? AND scan_version = 3")))
        return false;
    query.addBindValue(gamePath);
    return query.exec() && query.next();
}

bool ModCatalogStore::save(const QString& gamePath, const QString& scannedAt,
                           const QVariantList& baseMods, const QVariantList& files,
                           const QVariantMap& overrides, const QVariantList& importedMods) {
    const bool ownsTransaction = !m_database.inTransaction();
    if (ownsTransaction && !m_database.beginTransaction())
        return false;
    QString error;
    const bool ok = writeCatalog(m_database.database(), gamePath, scannedAt, baseMods, files,
                                 overrides, importedMods, &error);
    if (ownsTransaction) {
        if (!ok)
            m_database.rollbackTransaction();
        else if (!m_database.commitTransaction()) {
            m_database.rollbackTransaction();
            return false;
        }
    }
    if (!ok)
        qWarning("ModCatalogStore::save: %s", qPrintable(error));
    return ok;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QStringList ModCatalogStore::matchingModKeys(const QString& gamePath, const QString& searchQuery,
                                             // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
                                             int typeFilter, int stateFilter) const {
    QSqlQuery query(m_database.database());
    if (!query.prepare(QStringLiteral(R"(
        SELECT key FROM mods
        WHERE game_path = :game
          AND (:needle = '' OR instr(search_text, :needle) > 0)
          AND (:type = 0
               OR (:type = 3 AND type = 'Plugin')
               OR (:type = 1 AND EXISTS (
                   SELECT 1 FROM mod_components c
                   WHERE c.game_path = mods.game_path AND c.mod_key = mods.key
                     AND c.type = 'ASI'))
               OR (:type = 2 AND EXISTS (
                   SELECT 1 FROM mod_components c
                   WHERE c.game_path = mods.game_path AND c.mod_key = mods.key
                     AND c.type IN ('LML', 'REPLACE', 'STREAM'))))
          AND (:state = 0
               OR (:state = 1 AND EXISTS (
                   SELECT 1 FROM mod_components c
                   WHERE c.game_path = mods.game_path AND c.mod_key = mods.key
                     AND c.state = 'enabled'))
               OR (:state = 2 AND EXISTS (
                   SELECT 1 FROM mod_components c
                   WHERE c.game_path = mods.game_path AND c.mod_key = mods.key
                     AND c.state = 'disabled')))
        ORDER BY rowid)")))
        return {};
    QString needle = searchQuery.trimmed().toCaseFolded();
    if (needle.isNull())
        needle = QStringLiteral("");
    query.bindValue(QStringLiteral(":game"), gamePath);
    query.bindValue(QStringLiteral(":needle"), needle);
    query.bindValue(QStringLiteral(":type"), typeFilter);
    query.bindValue(QStringLiteral(":state"), stateFilter);
    if (!query.exec())
        return {};
    QStringList keys;
    while (query.next())
        keys.append(query.value(0).toString());
    return keys;
}

QVariantList ModCatalogStore::loadPresets(const QString& gamePath) const {
    QSqlQuery query(m_database.database());
    if (!query.prepare(QStringLiteral(
            "SELECT payload_json FROM presets WHERE game_path = ? ORDER BY position, rowid")))
        return {};
    query.addBindValue(gamePath);
    if (!query.exec())
        return {};
    QVariantList presets;
    while (query.next())
        presets.append(readJsonMap(query.value(0).toString()));
    return presets;
}

bool ModCatalogStore::savePresets(const QString& gamePath, const QVariantList& presets) {
    const bool ownsTransaction = !m_database.inTransaction();
    if (ownsTransaction && !m_database.beginTransaction())
        return false;
    bool ok = writePresets(m_database.database(), gamePath, presets);
    if (ownsTransaction) {
        if (!ok)
            m_database.rollbackTransaction();
        else if (!m_database.commitTransaction()) {
            m_database.rollbackTransaction();
            return false;
        }
    }
    return ok;
}

QVariantMap ModCatalogStore::loadSafeModeSnapshot(const QString& gamePath) const {
    QSqlQuery query(m_database.database());
    if (!query.prepare(
            QStringLiteral("SELECT payload_json FROM safe_mode_snapshots WHERE game_path = ?")))
        return {};
    query.addBindValue(gamePath);
    if (!query.exec() || !query.next())
        return {};
    return readJsonMap(query.value(0).toString());
}

bool ModCatalogStore::saveSafeModeSnapshot(const QString& gamePath, const QVariantMap& snapshot) {
    const bool ownsTransaction = !m_database.inTransaction();
    if (ownsTransaction && !m_database.beginTransaction())
        return false;
    bool ok = writeSafeModeSnapshot(m_database.database(), gamePath, snapshot);
    if (ownsTransaction) {
        if (!ok)
            m_database.rollbackTransaction();
        else if (!m_database.commitTransaction()) {
            m_database.rollbackTransaction();
            return false;
        }
    }
    return ok;
}

bool ModCatalogStore::importLegacyCatalog(const QString& scanGamePath, const QString& cacheJson,
                                          const QString& overridesJson, const QString& importedJson,
                                          const QString& safeModeGamePath,
                                          const QString& safeModeSnapshotJson,
                                          const QVariantList& legacyPresets,
                                          const QString& presetGamePath) {
    const QSqlDatabase db = m_database.database();
    const QVariantMap overrides =
        overridesJson.isEmpty() ? QVariantMap{} : readJsonMap(overridesJson);
    const QVariantList imported =
        importedJson.isEmpty() ? QVariantList{} : readJsonArray(importedJson);
    if (!scanGamePath.isEmpty()) {
        const QVariantMap cache = readJsonMap(cacheJson);
        if (!cacheJson.isEmpty() && cache.value(QStringLiteral("scanVersion")).toInt() == 3) {
            QString error;
            if (!writeCatalog(db, scanGamePath, cache.value(QStringLiteral("scannedAt")).toString(),
                              cache.value(QStringLiteral("mods")).toList(),
                              cache.value(QStringLiteral("files")).toList(), overrides, imported,
                              &error)) {
                qWarning("Legacy mod catalog migration failed: %s", qPrintable(error));
                return false;
            }
        } else if ((!overridesJson.isEmpty() || !importedJson.isEmpty()) &&
                   !writeOverridesAndImported(db, scanGamePath, overrides, imported)) {
            return false;
        }
    }
    if (!safeModeGamePath.isEmpty() && !safeModeSnapshotJson.isEmpty()) {
        if (!writeSafeModeSnapshot(db, safeModeGamePath, readJsonMap(safeModeSnapshotJson)))
            return false;
    }
    if (!legacyPresets.isEmpty() && !presetGamePath.isEmpty()) {
        if (!writePresets(db, presetGamePath, legacyPresets))
            return false;
    }
    return true;
}
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
void ModCatalogStore::applyImportedMetadata(QVariantList& baseMods, QVariantList& files,
                                            QVariantList& importedMods, const QString& gamePath) {
    for (QVariant& importedValue : importedMods) {
        QVariantMap imported = importedValue.toMap();
        imported.insert("imported", true);
        const QString key = imported.value("key").toString();
        if (imported.value("type").toString() == QStringLiteral("Plugin")) {
            bool replaced = false;
            for (QVariant& value : baseMods) {
                if (value.toMap().value("key").toString() == key) {
                    value = imported;
                    replaced = true;
                    break;
                }
            }
            if (!replaced)
                baseMods.append(imported);
            importedValue = imported;
            continue;
        }
        QVariantList importedComponents = imported.value("components").toList();
        QSet<QString> existingComponentPaths;
        for (const QVariant& componentValue : std::as_const(importedComponents)) {
            existingComponentPaths.insert(
                QDir::fromNativeSeparators(componentValue.toMap().value("path").toString()));
        }
        // Older imports predate direct lml/replace and lml/stream components.
        // Derive them from the package members Satchel already recorded.
        for (const QVariant& member : imported.value("members").toList()) {
            const QString memberPath = QDir::fromNativeSeparators(member.toString());
            if (!ModComponents::isDirectLmlPath(memberPath) ||
                existingComponentPaths.contains(memberPath) ||
                existingComponentPaths.contains(memberPath + QStringLiteral(".disabled")))
                continue;
            QString componentPath = memberPath;
            bool enabled = true;
            bool canToggle = true;
            QString hint;
            if (!gamePath.isEmpty()) {
                const QDir root(gamePath);
                const QFileInfo active(root.filePath(memberPath));
                const QFileInfo disabled(root.filePath(memberPath + QStringLiteral(".disabled")));
                if (active.exists() && active.isFile() && !active.isSymLink()) {
                    enabled = true;
                } else if (disabled.exists() && disabled.isFile() && !disabled.isSymLink()) {
                    enabled = false;
                    componentPath = memberPath + QStringLiteral(".disabled");
                } else {
                    canToggle = false;
                    hint = QStringLiteral(
                        "This direct LML file is missing. Rescan or reinstall the mod.");
                }
            }
            importedComponents.append(
                ModComponents::makeDirectLmlComponent(componentPath, enabled, canToggle, hint));
            existingComponentPaths.insert(componentPath);
        }
        imported.insert("components", importedComponents);

        if (!importedComponents.isEmpty()) {
            QSet<QString> componentKeys;
            for (const QVariant& component : importedComponents)
                componentKeys.insert(component.toMap().value("key").toString());

            for (auto it = baseMods.begin(); it != baseMods.end();) {
                const QVariantMap base = it->toMap();
                bool overlaps = base.value("key").toString() == key;
                for (const QVariant& component : base.value("components").toList())
                    overlaps |= componentKeys.contains(component.toMap().value("key").toString());
                if (!overlaps) {
                    ++it;
                    continue;
                }

                QVariantMap currentByKey;
                for (const QVariant& component : base.value("components").toList()) {
                    const QVariantMap part = component.toMap();
                    currentByKey.insert(part.value("key").toString(), part);
                }
                QVariantList mergedComponents;
                for (const QVariant& component : importedComponents) {
                    QVariantMap part = component.toMap();
                    const QVariantMap current =
                        currentByKey.value(part.value("key").toString()).toMap();
                    if (!current.isEmpty()) {
                        part.insert("path", current.value("path"));
                        part.insert("enabled", current.value("enabled"));
                        part.insert("state", current.value("state"));
                        part.insert("canToggle", current.value("canToggle"));
                        part.insert("toggleHint", current.value("toggleHint"));
                    }
                    mergedComponents.append(part);
                }
                imported.insert("components", mergedComponents);
                if (mergedComponents.size() == 1) {
                    const QVariantMap component = mergedComponents.constFirst().toMap();
                    for (const QString& field :
                         {QStringLiteral("path"), QStringLiteral("enabled"),
                          QStringLiteral("state"), QStringLiteral("canToggle"),
                          QStringLiteral("toggleHint")})
                        imported.insert(field, component.value(field));
                }
                it = baseMods.erase(it);
            }
            baseMods.append(imported);
            if (importedComponents.size() > 1) {
                refreshMixedAggregate(imported);
                int asiCount = 0;
                int lmlCount = 0;
                int rootCount = 0;
                int directCount = 0;
                for (const QVariant& component : imported.value("components").toList()) {
                    const QString type = component.toMap().value("type").toString();
                    if (type == QStringLiteral("ASI"))
                        ++asiCount;
                    else if (type == QStringLiteral("LML"))
                        ++lmlCount;
                    else if (type == QStringLiteral("ROOT"))
                        ++rootCount;
                    else if (ModComponents::isDirectLmlType(type))
                        ++directCount;
                }
                QStringList parts;
                if (asiCount > 0)
                    parts.append(QStringLiteral("%1 ASI").arg(asiCount));
                if (lmlCount > 0)
                    parts.append(QStringLiteral("%1 LML").arg(lmlCount));
                if (rootCount > 0)
                    parts.append(QStringLiteral("%1 root folder%2")
                                     .arg(rootCount)
                                     .arg(rootCount == 1 ? QString{} : QStringLiteral("s")));
                if (directCount > 0)
                    parts.append(QStringLiteral("%1 direct LML file%2")
                                     .arg(directCount)
                                     .arg(directCount == 1 ? QString{} : QStringLiteral("s")));
                imported.insert("bundleLabel", parts.join(QStringLiteral(" · ")));
                baseMods.last() = imported;
            }
        } else {
            bool replaced = false;
            for (QVariant& value : baseMods) {
                if (value.toMap().value("key").toString() == key) {
                    value = imported;
                    replaced = true;
                    break;
                }
            }
            if (!replaced)
                baseMods.append(imported);
        }
        importedValue = baseMods.last().toMap();
        for (const QVariant& member : imported.value("members").toList()) {
            const QString path = member.toString();
            const QString kind = QFileInfo(path).suffix().toCaseFolded();
            if (kind != "ini" && kind != "log")
                continue;
            const bool found =
                std::any_of(files.cbegin(), files.cend(), [&path](const QVariant& f) {
                    return f.toMap().value("path").toString() == path;
                });
            if (!found)
                files.append(QVariantMap{{"path", path}, {"kind", kind}});
        }
    }
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QVariantList ModCatalogStore::applyOverrides(const QVariantList& baseMods,
                                             const QVariantList& files,
                                             const QVariantMap& overrides) {
    QVariantList mods = baseMods;
    QSet<QString> availableFiles;
    for (const QVariant& candidate : std::as_const(files))
        availableFiles.insert(candidate.toMap().value("path").toString());
    for (QVariant& modValue : mods) {
        QVariantMap mod = modValue.toMap();
        if (mod.value("components").toList().isEmpty() &&
            (mod.value("type").toString() == "ASI" || mod.value("type").toString() == "LML")) {
            mod.insert("components",
                       QVariantList{QVariantMap{{"key", mod.value("key")},
                                                {"type", mod.value("type")},
                                                {"path", mod.value("path")},
                                                {"enabled", mod.value("enabled")},
                                                {"state", mod.value("state")},
                                                {"canToggle", mod.value("canToggle")},
                                                {"toggleHint", mod.value("toggleHint")}}});
        }
        const QVariantMap override = overrides.value(mod.value("key").toString()).toMap();
        const QString customName = override.value("name").toString().trimmed();
        mod.insert("customName", !customName.isEmpty());
        if (!customName.isEmpty())
            mod.insert("name", customName);
        if (override.contains("nexus")) {
            const QVariantMap nexus = override.value("nexus").toMap();
            if (nexus.isEmpty())
                mod.remove("nexus");
            else
                mod.insert("nexus", nexus);
        }
        for (const QString& kind : {QStringLiteral("ini"), QStringLiteral("log")}) {
            const QString chosen = override.value(kind).toString();
            if (!chosen.isEmpty() && availableFiles.contains(chosen)) {
                mod.insert(kind + "Path", chosen);
                mod.insert(kind + "Source", "manual");
            } else {
                const QString path = mod.value(kind + "Path").toString();
                int matchingMembers = 0;
                bool pathInPackage = false;
                for (const QVariant& member : mod.value("members").toList()) {
                    const QString memberPath = member.toString();
                    if (QFileInfo(memberPath).suffix().compare(kind, Qt::CaseInsensitive) == 0) {
                        ++matchingMembers;
                        pathInPackage |= memberPath == path;
                    }
                }
                mod.insert(kind + "Source",
                           path.isEmpty() ? QString{}
                           : mod.value("imported").toBool() && matchingMembers == 1 && pathInPackage
                               ? QStringLiteral("package")
                               : QStringLiteral("inferred"));
            }
            mod.insert(kind, !mod.value(kind + "Path").toString().isEmpty());
        }
        modValue = mod;
    }

    return mods;
}
