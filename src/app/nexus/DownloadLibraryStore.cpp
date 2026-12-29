#include "DownloadLibraryStore.h"

#include "../storage/AppDatabase.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

namespace {
QString jsonText(const QVariant& value) {
    return QString::fromUtf8(QJsonDocument::fromVariant(value).toJson(QJsonDocument::Compact));
}

QVariantMap readJsonMap(const QString& text) {
    return QJsonDocument::fromJson(text.toUtf8()).object().toVariantMap();
}
} // namespace

DownloadLibraryStore::DownloadLibraryStore(AppDatabase& database) : m_database(database) {}

QVariantList DownloadLibraryStore::load() const {
    QSqlQuery query(m_database.database());
    if (!query.prepare(
            QStringLiteral("SELECT payload_json FROM download_entries ORDER BY position, rowid")))
        return {};
    if (!query.exec())
        return {};
    QVariantList entries;
    while (query.next())
        entries.append(readJsonMap(query.value(0).toString()));
    return entries;
}

bool DownloadLibraryStore::save(const QVariantList& entries) const {
    const bool ownsTransaction = !m_database.inTransaction();
    if (ownsTransaction && !m_database.beginTransaction())
        return false;

    QSqlDatabase db = m_database.database();
    QSqlQuery query(db);
    bool ok = query.exec(QStringLiteral("DELETE FROM download_entries"));
    const QString insertSql = QStringLiteral(R"(
        INSERT INTO download_entries
            (id, path, file_name, name, version, file_group_name, mod_id, file_id,
             version_id, uploaded_at, source_url, purpose, state, error, size_bytes,
             script_hook, downloaded_at, position, payload_json)
        VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?))");
    for (qsizetype index = 0; ok && index < entries.size(); ++index) {
        const QVariantMap entry = entries.at(index).toMap();
        ok = query.prepare(insertSql);
        if (!ok)
            break;
        query.addBindValue(entry.value(QStringLiteral("id")).toString());
        query.addBindValue(entry.value(QStringLiteral("path")).toString());
        query.addBindValue(entry.value(QStringLiteral("fileName")).toString());
        query.addBindValue(entry.value(QStringLiteral("name")).toString());
        query.addBindValue(entry.value(QStringLiteral("version")).toString());
        query.addBindValue(entry.value(QStringLiteral("fileGroupName")).toString());
        query.addBindValue(entry.value(QStringLiteral("modId")).toString());
        query.addBindValue(entry.value(QStringLiteral("fileId")).toString());
        query.addBindValue(entry.value(QStringLiteral("versionId")).toString());
        query.addBindValue(entry.value(QStringLiteral("uploadedAt")).toString());
        query.addBindValue(entry.value(QStringLiteral("sourceUrl")).toString());
        query.addBindValue(entry.value(QStringLiteral("purpose")).toString());
        query.addBindValue(entry.value(QStringLiteral("state")).toString());
        query.addBindValue(entry.value(QStringLiteral("error")).toString());
        query.addBindValue(entry.value(QStringLiteral("sizeBytes")).toLongLong());
        query.addBindValue(entry.value(QStringLiteral("scriptHook")).toBool() ? 1 : 0);
        query.addBindValue(entry.value(QStringLiteral("downloadedAt")).toString());
        query.addBindValue(static_cast<qint64>(index));
        query.addBindValue(jsonText(entry));
        ok = query.exec();
    }

    if (ownsTransaction) {
        if (!ok)
            m_database.rollbackTransaction();
        else if (!m_database.commitTransaction()) {
            m_database.rollbackTransaction();
            ok = false;
        }
    }
    if (!ok)
        qWarning("DownloadLibraryStore::save: %s", qPrintable(query.lastError().text()));
    return ok;
}

bool DownloadLibraryStore::importLegacyEntries(const QVariantList& entries) const {
    return save(entries);
}
