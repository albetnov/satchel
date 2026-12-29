#pragma once

#include <QString>
#include <QVariantMap>

class AppDatabase;

class DependencyScanStore final {
  public:
    explicit DependencyScanStore(AppDatabase& database);

    QVariantMap load(const QString& gamePath) const;
    bool save(const QString& gamePath, const QVariantMap& scan, QString* error = nullptr) const;
    bool recordOptiScalerVersion(const QString& gamePath, const QString& version,
                                 QString* error = nullptr) const;

    // Imports legacy QSettings values inside the caller's transaction.
    bool importLegacyScan(const QString& gamePath, const QVariantMap& scan);

  private:
    AppDatabase& m_database;
};
