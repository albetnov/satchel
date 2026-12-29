#pragma once

#include <QString>

class AppDatabase;
class SecretStore;
class DependencyScanStore;
class DownloadLibraryStore;
class ModCatalogStore;

// One-time import of data keys left in legacy satchel.ini into SQLite.
// Preferences (Game/, Nexus/, Downloads/archiveCleanupMode, Run/) are untouched.
class LegacyIniMigration final {
  public:
    static bool run(const QString& settingsFilePath, AppDatabase& database,
                    ModCatalogStore& modStore, DependencyScanStore& dependencyStore,
                    DownloadLibraryStore& downloadStore, SecretStore& secretStore,
                    QString* error = nullptr);
};
