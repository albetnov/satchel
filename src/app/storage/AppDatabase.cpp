#include "AppDatabase.h"

#include <QDir>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <utility>

namespace {
constexpr int kSchemaVersion = 1;

QStringList schemaStatements() {
    return {
        QStringLiteral(R"(
            CREATE TABLE IF NOT EXISTS app_meta (
                key TEXT PRIMARY KEY,
                value TEXT
            ))"),
        // Derived scan state, cached mod catalog, and user edits.
        QStringLiteral(R"(
            CREATE TABLE IF NOT EXISTS mod_scan_state (
                game_path TEXT PRIMARY KEY,
                scan_version INTEGER NOT NULL,
                scanned_at TEXT
            ))"),
        QStringLiteral(R"(
            CREATE TABLE IF NOT EXISTS mods (
                game_path TEXT NOT NULL,
                key TEXT NOT NULL,
                name TEXT,
                stem TEXT,
                type TEXT,
                path TEXT,
                state TEXT,
                enabled INTEGER NOT NULL DEFAULT 0,
                can_toggle INTEGER NOT NULL DEFAULT 0,
                toggle_hint TEXT,
                ini INTEGER NOT NULL DEFAULT 0,
                ini_path TEXT,
                log INTEGER NOT NULL DEFAULT 0,
                log_path TEXT,
                imported INTEGER NOT NULL DEFAULT 0,
                source_name TEXT,
                bundle_label TEXT,
                search_text TEXT,
                payload_json TEXT NOT NULL,
                PRIMARY KEY (game_path, key)
            ))"),
        QStringLiteral(R"(
            CREATE INDEX IF NOT EXISTS mods_name_idx ON mods (game_path, name COLLATE NOCASE))"),
        QStringLiteral(R"(
            CREATE INDEX IF NOT EXISTS mods_type_idx ON mods (game_path, type))"),
        QStringLiteral(R"(
            CREATE INDEX IF NOT EXISTS mods_state_idx ON mods (game_path, state))"),
        QStringLiteral(R"(
            CREATE TABLE IF NOT EXISTS mod_components (
                game_path TEXT NOT NULL,
                mod_key TEXT NOT NULL,
                key TEXT NOT NULL,
                type TEXT,
                path TEXT,
                state TEXT,
                enabled INTEGER NOT NULL DEFAULT 0,
                can_toggle INTEGER NOT NULL DEFAULT 0,
                toggle_hint TEXT,
                payload_json TEXT NOT NULL,
                PRIMARY KEY (game_path, mod_key, key),
                FOREIGN KEY (game_path, mod_key)
                    REFERENCES mods (game_path, key) ON DELETE CASCADE
            ))"),
        QStringLiteral(R"(
            CREATE INDEX IF NOT EXISTS mod_components_path_idx
                ON mod_components (path COLLATE NOCASE))"),
        QStringLiteral(R"(
            CREATE INDEX IF NOT EXISTS mod_components_type_state_idx
                ON mod_components (game_path, type, state))"),
        QStringLiteral(R"(
            CREATE TABLE IF NOT EXISTS mod_members (
                game_path TEXT NOT NULL,
                mod_key TEXT NOT NULL,
                path TEXT,
                PRIMARY KEY (game_path, mod_key, path),
                FOREIGN KEY (game_path, mod_key)
                    REFERENCES mods (game_path, key) ON DELETE CASCADE
            ))"),
        QStringLiteral(R"(
            CREATE INDEX IF NOT EXISTS mod_members_path_idx
                ON mod_members (path COLLATE NOCASE))"),
        QStringLiteral(R"(
            CREATE TABLE IF NOT EXISTS mod_files (
                game_path TEXT NOT NULL,
                path TEXT NOT NULL,
                kind TEXT,
                PRIMARY KEY (game_path, path)
            ))"),
        QStringLiteral(R"(
            CREATE INDEX IF NOT EXISTS mod_files_kind_idx ON mod_files (game_path, kind))"),
        QStringLiteral(R"(
            CREATE TABLE IF NOT EXISTS mod_overrides (
                game_path TEXT NOT NULL,
                mod_key TEXT NOT NULL,
                payload_json TEXT NOT NULL,
                PRIMARY KEY (game_path, mod_key)
            ))"),
        QStringLiteral(R"(
            CREATE TABLE IF NOT EXISTS imported_mods (
                game_path TEXT NOT NULL,
                key TEXT NOT NULL,
                position INTEGER NOT NULL,
                payload_json TEXT NOT NULL,
                PRIMARY KEY (game_path, key)
            ))"),
        QStringLiteral(R"(
            CREATE TABLE IF NOT EXISTS presets (
                game_path TEXT NOT NULL,
                id TEXT NOT NULL,
                name TEXT,
                position INTEGER NOT NULL,
                payload_json TEXT NOT NULL,
                PRIMARY KEY (game_path, id)
            ))"),
        QStringLiteral(R"(
            CREATE TABLE IF NOT EXISTS preset_mods (
                game_path TEXT NOT NULL,
                preset_id TEXT NOT NULL,
                mod_key TEXT NOT NULL,
                component_key TEXT NOT NULL,
                PRIMARY KEY (game_path, preset_id, mod_key, component_key),
                FOREIGN KEY (game_path, preset_id)
                    REFERENCES presets (game_path, id) ON DELETE CASCADE
            ))"),
        QStringLiteral(R"(
            CREATE INDEX IF NOT EXISTS preset_mods_mod_key_idx ON preset_mods (mod_key))"),
        QStringLiteral(R"(
            CREATE TABLE IF NOT EXISTS safe_mode_snapshots (
                game_path TEXT PRIMARY KEY,
                payload_json TEXT NOT NULL
            ))"),
        // Dependency scan cache and recorded installation facts.
        QStringLiteral(R"(
            CREATE TABLE IF NOT EXISTS dependency_scans (
                game_path TEXT PRIMARY KEY,
                scanned_at TEXT,
                optiscaler INTEGER NOT NULL DEFAULT 0,
                lml INTEGER NOT NULL DEFAULT 0,
                scripthook INTEGER NOT NULL DEFAULT 0,
                dinput8_loader INTEGER NOT NULL DEFAULT 0,
                payload_json TEXT NOT NULL
            ))"),
        QStringLiteral(R"(
            CREATE TABLE IF NOT EXISTS dependency_evidence (
                game_path TEXT NOT NULL,
                kind TEXT NOT NULL,
                path TEXT NOT NULL,
                PRIMARY KEY (game_path, kind, path)
            ))"),
        QStringLiteral(R"(
            CREATE INDEX IF NOT EXISTS dependency_evidence_path_idx
                ON dependency_evidence (path COLLATE NOCASE))"),
        QStringLiteral(R"(
            CREATE TABLE IF NOT EXISTS dependency_installs (
                game_path TEXT PRIMARY KEY,
                optiscaler_version TEXT NOT NULL
            ))"),
        // Nexus download library.
        QStringLiteral(R"(
            CREATE TABLE IF NOT EXISTS download_entries (
                id TEXT PRIMARY KEY,
                path TEXT,
                file_name TEXT,
                name TEXT,
                version TEXT,
                file_group_name TEXT,
                mod_id TEXT,
                file_id TEXT,
                version_id TEXT,
                uploaded_at TEXT,
                source_url TEXT,
                purpose TEXT,
                state TEXT,
                error TEXT,
                size_bytes INTEGER NOT NULL DEFAULT 0,
                script_hook INTEGER NOT NULL DEFAULT 0,
                downloaded_at TEXT,
                position INTEGER NOT NULL DEFAULT 0,
                payload_json TEXT NOT NULL
            ))"),
        QStringLiteral(R"(
            CREATE INDEX IF NOT EXISTS download_entries_state_idx ON download_entries (state))"),
        QStringLiteral(R"(
            CREATE INDEX IF NOT EXISTS download_entries_purpose_idx
                ON download_entries (purpose))"),
        QStringLiteral(R"(
            CREATE INDEX IF NOT EXISTS download_entries_mod_file_idx
                ON download_entries (mod_id, file_id))"),
        QStringLiteral(R"(
            CREATE INDEX IF NOT EXISTS download_entries_path_idx ON download_entries (path))"),
    };
}
} // namespace

AppDatabase::AppDatabase(QString filePath) : m_filePath(std::move(filePath)) {}

AppDatabase::~AppDatabase() { close(); }

QString AppDatabase::filePath() const { return m_filePath; }

bool AppDatabase::open(QString* error) {
    if (m_open)
        return true;
    if (!QSqlDatabase::isDriverAvailable(QStringLiteral("QSQLITE"))) {
        if (error)
            *error = QStringLiteral("Satchel could not find the Qt SQLite driver (QSQLITE).");
        return false;
    }
    if (m_filePath.isEmpty()) {
        if (error)
            *error = QStringLiteral("Satchel's data store path is empty.");
        return false;
    }
    if (!QDir().mkpath(QFileInfo(m_filePath).absolutePath())) {
        if (error)
            *error = QStringLiteral("Satchel could not create the folder for %1.").arg(m_filePath);
        return false;
    }

    m_connectionName =
        QStringLiteral("satchel-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    m_database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    m_database.setDatabaseName(m_filePath);
    if (!m_database.open()) {
        const QString text = m_database.lastError().text();
        close();
        if (error)
            *error = QStringLiteral("Satchel could not open its data store %1: %2")
                         .arg(m_filePath, text);
        return false;
    }
    m_open = true;

    for (const char* pragma : {"PRAGMA journal_mode=WAL", "PRAGMA busy_timeout=5000",
                               "PRAGMA synchronous=NORMAL", "PRAGMA foreign_keys=ON"}) {
        QSqlQuery query(m_database);
        if (!query.exec(QString::fromLatin1(pragma))) {
            if (error)
                *error = QStringLiteral("Satchel could not configure its data store: %1")
                             .arg(query.lastError().text());
            close();
            return false;
        }
    }
    if (!ensureSchema(error)) {
        close();
        return false;
    }
    return true;
}

bool AppDatabase::ensureSchema(QString* error) {
    QSqlQuery versionQuery(m_database);
    if (!versionQuery.exec(QStringLiteral("PRAGMA user_version"))) {
        if (error)
            *error = QStringLiteral("Satchel could not read its data store version: %1")
                         .arg(versionQuery.lastError().text());
        return false;
    }
    int version = 0;
    if (versionQuery.next())
        version = versionQuery.value(0).toInt();
    if (version > kSchemaVersion) {
        if (error)
            *error = QStringLiteral("Satchel's data store is newer than this version of the app.");
        return false;
    }
    if (version == kSchemaVersion)
        return true;

    if (!beginTransaction()) {
        if (error)
            *error = QStringLiteral("Satchel could not start a data store transaction.");
        return false;
    }
    for (const QString& statement : schemaStatements()) {
        if (!exec(statement, error)) {
            rollbackTransaction();
            return false;
        }
    }
    if (!exec(QStringLiteral("PRAGMA user_version = %1").arg(kSchemaVersion), error)) {
        rollbackTransaction();
        return false;
    }
    if (!commitTransaction()) {
        if (error)
            *error = QStringLiteral("Satchel could not finish creating its data store: %1")
                         .arg(lastError());
        return false;
    }
    return true;
}

bool AppDatabase::isOpen() const { return m_open; }

QSqlDatabase AppDatabase::database() const { return m_open ? m_database : QSqlDatabase{}; }

QString AppDatabase::lastError() const {
    return m_open ? m_database.lastError().text() : QString{};
}

bool AppDatabase::beginTransaction() {
    if (!m_open || m_inTransaction)
        return false;
    if (!m_database.transaction())
        return false;
    m_inTransaction = true;
    return true;
}

bool AppDatabase::commitTransaction() {
    if (!m_inTransaction)
        return false;
    const bool committed = m_database.commit();
    m_inTransaction = false;
    return committed;
}

bool AppDatabase::rollbackTransaction() {
    if (!m_inTransaction)
        return false;
    const bool rolledBack = m_database.rollback();
    m_inTransaction = false;
    return rolledBack;
}

bool AppDatabase::inTransaction() const { return m_inTransaction; }

bool AppDatabase::exec(const QString& sql, QString* error) {
    QSqlQuery query(m_database);
    if (query.exec(sql))
        return true;
    if (error)
        *error = QStringLiteral("Satchel could not update its data store: %1")
                     .arg(query.lastError().text());
    return false;
}

void AppDatabase::close() {
    m_database = QSqlDatabase{};
    m_open = false;
    m_inTransaction = false;
    if (!m_connectionName.isEmpty()) {
        QSqlDatabase::removeDatabase(m_connectionName);
        m_connectionName.clear();
    }
}
