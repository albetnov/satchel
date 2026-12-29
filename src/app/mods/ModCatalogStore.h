#pragma once

#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class AppDatabase;

class ModCatalogStore final {
  public:
    struct State {
        QString scannedAt;
        QVariantList baseMods;
        QVariantList files;
        QVariantMap overrides;
        QVariantList importedMods;
        bool hasScan = false;
    };

    explicit ModCatalogStore(AppDatabase& database);

    State load(const QString& gamePath) const;
    bool hasSavedScan(const QString& gamePath) const;
    bool save(const QString& gamePath, const QString& scannedAt, const QVariantList& baseMods,
              const QVariantList& files, const QVariantMap& overrides,
              const QVariantList& importedMods);
    QStringList matchingModKeys(const QString& gamePath, const QString& searchQuery,
                                int typeFilter = 0, int stateFilter = 0) const;

    QVariantList loadPresets(const QString& gamePath) const;
    bool savePresets(const QString& gamePath, const QVariantList& presets);
    QVariantMap loadSafeModeSnapshot(const QString& gamePath) const;
    bool saveSafeModeSnapshot(const QString& gamePath, const QVariantMap& snapshot);

    // Imports legacy QSettings values inside the caller's transaction.
    bool importLegacyCatalog(const QString& scanGamePath, const QString& cacheJson,
                             const QString& overridesJson, const QString& importedJson,
                             const QString& safeModeGamePath, const QString& safeModeSnapshotJson,
                             const QVariantList& legacyPresets, const QString& presetGamePath);

    static void applyImportedMetadata(QVariantList& baseMods, QVariantList& files,
                                      QVariantList& importedMods, const QString& gamePath = {});
    static QVariantList applyOverrides(const QVariantList& baseMods, const QVariantList& files,
                                       const QVariantMap& overrides);

  private:
    AppDatabase& m_database;
};
