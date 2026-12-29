#include "DependencyScanStore.h"

#include "../storage/AppDatabase.h"

#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <utility>

namespace {
QString normalizedPath(const QString& path) {
    return QDir::cleanPath(QDir::fromNativeSeparators(path.trimmed()));
}

QString jsonText(const QVariant& value) {
    return QString::fromUtf8(QJsonDocument::fromVariant(value).toJson(QJsonDocument::Compact));
}

QVariantMap readJsonMap(const QString& text) {
    return QJsonDocument::fromJson(text.toUtf8()).object().toVariantMap();
}

QStringList evidenceKeys() {
    return {QStringLiteral("optiscalerEvidence"), QStringLiteral("lmlEvidence"),
            QStringLiteral("scripthookEvidence"), QStringLiteral("dinput8LoaderEvidence")};
}

bool writeScan(const QSqlDatabase& db, const QString& gamePath, const QVariantMap& scan,
               QString* error) {
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("DELETE FROM dependency_evidence WHERE game_path = ?"))) {
        if (error)
            *error = query.lastError().text();
        return false;
    }
    query.addBindValue(gamePath);
    if (!query.exec()) {
        if (error)
            *error = query.lastError().text();
        return false;
    }
    if (!query.prepare(QStringLiteral("DELETE FROM dependency_scans WHERE game_path = ?"))) {
        if (error)
            *error = query.lastError().text();
        return false;
    }
    query.addBindValue(gamePath);
    if (!query.exec()) {
        if (error)
            *error = query.lastError().text();
        return false;
    }
    if (!query.prepare(QStringLiteral(R"(
            INSERT INTO dependency_scans
                (game_path, scanned_at, optiscaler, lml, scripthook, dinput8_loader, payload_json)
            VALUES (?, ?, ?, ?, ?, ?, ?))"))) {
        if (error)
            *error = query.lastError().text();
        return false;
    }
    query.addBindValue(gamePath);
    query.addBindValue(scan.value(QStringLiteral("scannedAt")).toString());
    query.addBindValue(scan.value(QStringLiteral("optiscaler")).toBool() ? 1 : 0);
    query.addBindValue(scan.value(QStringLiteral("lml")).toBool() ? 1 : 0);
    query.addBindValue(scan.value(QStringLiteral("scripthook")).toBool() ? 1 : 0);
    query.addBindValue(scan.value(QStringLiteral("dinput8Loader")).toBool() ? 1 : 0);
    query.addBindValue(jsonText(scan));
    if (!query.exec()) {
        if (error)
            *error = query.lastError().text();
        return false;
    }
    for (const QString& kind : evidenceKeys()) {
        for (const QString& path : scan.value(kind).toStringList()) {
            if (!query.prepare(QStringLiteral(
                    "INSERT OR IGNORE INTO dependency_evidence (game_path, kind, path) "
                    "VALUES (?, ?, ?)"))) {
                if (error)
                    *error = query.lastError().text();
                return false;
            }
            query.addBindValue(gamePath);
            query.addBindValue(kind);
            query.addBindValue(path);
            if (!query.exec()) {
                if (error)
                    *error = query.lastError().text();
                return false;
            }
        }
    }
    return true;
}
} // namespace

DependencyScanStore::DependencyScanStore(AppDatabase& database) : m_database(database) {}

QVariantMap DependencyScanStore::load(const QString& gamePath) const {
    QSqlQuery query(m_database.database());
    if (!query.prepare(
            QStringLiteral("SELECT payload_json FROM dependency_scans WHERE game_path = ?")))
        return {};
    query.addBindValue(normalizedPath(gamePath));
    if (!query.exec() || !query.next())
        return {};
    QVariantMap result = readJsonMap(query.value(0).toString());
    // JSON round-trips QStringList as QVariantList; restore the typed lists.
    for (const QString& key : evidenceKeys()) {
        const QVariant evidence = result.value(key);
        if (evidence.isValid())
            result.insert(key, evidence.toStringList());
    }
    if (query.prepare(QStringLiteral(
            "SELECT optiscaler_version FROM dependency_installs WHERE game_path = ?"))) {
        query.addBindValue(normalizedPath(gamePath));
        if (query.exec() && query.next())
            result.insert(QStringLiteral("optiscalerVersion"), query.value(0).toString());
    }
    return result;
}

bool DependencyScanStore::save(const QString& gamePath, const QVariantMap& scan,
                               QString* error) const {
    const bool ownsTransaction = !m_database.inTransaction();
    if (ownsTransaction && !m_database.beginTransaction()) {
        if (error)
            *error = QStringLiteral("Could not open a transaction in %1: %2")
                         .arg(m_database.filePath(), m_database.lastError());
        return false;
    }
    QString dbError;
    bool ok = writeScan(m_database.database(), normalizedPath(gamePath), scan, &dbError);
    if (ownsTransaction) {
        if (!ok)
            m_database.rollbackTransaction();
        else if (!m_database.commitTransaction()) {
            m_database.rollbackTransaction();
            ok = false;
        }
    }
    if (!ok && error) {
        const QString detail = dbError.isEmpty() ? m_database.lastError() : dbError;
        *error = QStringLiteral("Could not save dependency scan to %1: %2")
                     .arg(m_database.filePath(),
                          detail.isEmpty() ? QStringLiteral("data store unavailable") : detail);
    }
    return ok;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool DependencyScanStore::recordOptiScalerVersion(const QString& gamePath, const QString& version,
                                                  QString* error) const {
    QSqlDatabase db = m_database.database();
    QSqlQuery query(db);
    const QString path = normalizedPath(gamePath);
    const QString trimmed = version.trimmed();
    if (trimmed.isEmpty()) {
        if (!query.prepare(QStringLiteral("DELETE FROM dependency_installs WHERE game_path = ?"))) {
            if (error)
                *error = query.lastError().text();
            return false;
        }
        query.addBindValue(path);
    } else {
        if (!query.prepare(QStringLiteral(R"(
                INSERT INTO dependency_installs (game_path, optiscaler_version)
                VALUES (?, ?)
                ON CONFLICT(game_path) DO UPDATE SET optiscaler_version = excluded.optiscaler_version)"))) {
            if (error)
                *error = query.lastError().text();
            return false;
        }
        query.addBindValue(path);
        query.addBindValue(trimmed);
    }
    if (!query.exec()) {
        if (error)
            *error = query.lastError().text();
        return false;
    }
    return true;
}

bool DependencyScanStore::importLegacyScan(const QString& gamePath, const QVariantMap& scan) {
    QString error;
    if (!writeScan(m_database.database(), normalizedPath(gamePath), scan, &error))
        return false;
    const QString version = scan.value(QStringLiteral("optiscalerVersion")).toString();
    return version.isEmpty() || recordOptiScalerVersion(gamePath, version, &error);
}
