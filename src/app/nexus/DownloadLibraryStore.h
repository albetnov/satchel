#pragma once

#include <QVariantList>

class AppDatabase;

// Persists the Nexus download library in SQLite; cleanup preference stays in QSettings.
class DownloadLibraryStore final {
  public:
    explicit DownloadLibraryStore(AppDatabase& database);

    QVariantList load() const;
    bool save(const QVariantList& entries) const;
    bool importLegacyEntries(const QVariantList& entries) const;

  private:
    AppDatabase& m_database;
};
