#pragma once

#include <QSqlDatabase>
#include <QString>

// Owns Satchel's SQLite connection and schema. Settings stay in satchel.ini;
// this database holds derived caches, catalogs, presets, and the download library.
class AppDatabase final {
  public:
    explicit AppDatabase(QString filePath);
    ~AppDatabase();

    AppDatabase(const AppDatabase&) = delete;
    AppDatabase& operator=(const AppDatabase&) = delete;

    QString filePath() const;
    bool open(QString* error = nullptr);
    bool isOpen() const;
    QSqlDatabase database() const;
    QString lastError() const;

    bool beginTransaction();
    bool commitTransaction();
    bool rollbackTransaction();
    bool inTransaction() const;

    bool exec(const QString& sql, QString* error = nullptr);

  private:
    bool ensureSchema(QString* error);
    void close();

    QString m_filePath;
    QString m_connectionName;
    QSqlDatabase m_database;
    bool m_open = false;
    bool m_inTransaction = false;
};
