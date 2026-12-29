#pragma once

#include "ModCatalogStore.h"
#include "ModDeletionService.h"
#include "ModPackageService.h"
#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class AppDatabase;

class ModController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList mods READ mods NOTIFY scanResultChanged)
    Q_PROPERTY(QVariantList filteredMods READ filteredMods NOTIFY filteredModsChanged)
    Q_PROPERTY(QVariantList candidateFiles READ candidateFiles NOTIFY scanResultChanged)
    Q_PROPERTY(QVariantList presets READ presets NOTIFY presetsChanged)
    Q_PROPERTY(QString scannedAt READ scannedAt NOTIFY scanResultChanged)
    Q_PROPERTY(QString gamePath READ gamePath WRITE setGamePath NOTIFY gamePathChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(bool importing READ importing NOTIFY importingChanged)
    Q_PROPERTY(bool inspecting READ inspecting NOTIFY inspectingChanged)
    Q_PROPERTY(bool deleting READ deleting NOTIFY deletingChanged)
    Q_PROPERTY(QString backupLocation READ backupLocation NOTIFY backupLocationChanged)
    Q_PROPERTY(bool safeModeActive READ safeModeActive NOTIFY safeModeChanged)
    Q_PROPERTY(int safeModeAffectedCount READ safeModeAffectedCount NOTIFY scanResultChanged)

  public:
    explicit ModController(AppDatabase& database, QObject* parent = nullptr);
    ~ModController() override;

    QVariantList mods() const;
    QVariantList filteredMods() const;
    QVariantList candidateFiles() const;
    QVariantList presets() const;
    QString scannedAt() const;
    QString gamePath() const;
    void setGamePath(const QString& path);
    QString error() const;
    bool scanning() const;
    bool importing() const;
    bool inspecting() const;
    bool deleting() const;
    QString backupLocation() const;
    bool safeModeActive() const;

    Q_INVOKABLE void setModFilters(const QString& searchQuery, int typeFilter, int stateFilter);
    Q_INVOKABLE bool hasSavedScan(const QString& path) const;
    Q_INVOKABLE void scanAsync(const QString& path);
    Q_INVOKABLE bool renameMod(const QString& modKey, const QString& name);
    Q_INVOKABLE bool resetModName(const QString& modKey);
    Q_INVOKABLE bool deleteMod(const QString& modKey, const QStringList& associatedFiles);
    Q_INVOKABLE bool setModEnabled(const QString& modKey, bool enabled);
    Q_INVOKABLE bool savePresets(const QVariantList& presets);
    Q_INVOKABLE bool setModComponentEnabled(const QString& modKey, const QString& componentKey,
                                            bool enabled);
    Q_INVOKABLE int safeModeAffectedCount() const;
    Q_INVOKABLE bool applySafeMode();
    Q_INVOKABLE bool restoreSafeMode();
    Q_INVOKABLE bool associateFile(const QString& modKey, const QString& kind,
                                   const QString& relativePath);
    Q_INVOKABLE void clearAssociation(const QString& modKey, const QString& kind);
    Q_INVOKABLE bool setNexusAssociation(const QString& modKey, const QString& pageUrl);
    Q_INVOKABLE bool clearNexusAssociation(const QString& modKey);
    Q_INVOKABLE QVariantMap inspectPackage(const QString& sourcePath, const QString& target,
                                           const QString& modName);
    Q_INVOKABLE void inspectPackageAsync(const QString& sourcePath);
    Q_INVOKABLE QVariantMap inspectPackageFolder(const QString& sourcePath,
                                                 const QString& relativeFolder);
    Q_INVOKABLE QVariantMap previewTarget(const QString& target, const QString& modName) const;
    Q_INVOKABLE QStringList packageSourceFiles() const;
    Q_INVOKABLE QStringList packageIncludedFiles() const;
    Q_INVOKABLE bool setPackageFileIncluded(const QString& relativePath, bool included);
    Q_INVOKABLE bool setFomodPluginSelected(int stepIndex, int groupIndex, int pluginIndex,
                                            bool selected);
    Q_INVOKABLE bool clearFomodGroup(int stepIndex, int groupIndex);
    Q_INVOKABLE QVariantMap readPackageText(const QString& relativePath) const;
    Q_INVOKABLE void importPackage(const QString& sourcePath, const QString& target,
                                   const QString& modName, const QVariantMap& sourceMetadata = {});
    Q_INVOKABLE QStringList pluginTargetFiles(const QString& modKey) const;
    Q_INVOKABLE bool setPluginTargets(const QString& modKey, const QStringList& targetKeys);
    Q_INVOKABLE bool addPluginMapping(const QString& modKey, const QString& source,
                                      const QString& destination);
    Q_INVOKABLE bool updatePluginMapping(const QString& modKey, int index,
                                         const QString& destination);
    Q_INVOKABLE bool removePluginMapping(const QString& modKey, int index);
    Q_INVOKABLE bool applyPluginMappings(const QString& modKey);
    Q_INVOKABLE bool revertPluginTarget(const QString& modKey, const QString& targetKey);

  signals:
    void scanResultChanged();
    void filteredModsChanged();
    void presetsChanged();
    void gamePathChanged();
    void errorChanged();
    void scanningChanged();
    void importingChanged();
    void inspectingChanged();
    void deletingChanged();
    void backupLocationChanged();
    void safeModeChanged();
    void importFinished(bool success, const QString& message, const QString& backupPath);
    void packageInspected(const QVariantMap& preview);
    void deleteFinished(bool success, const QString& message);

  private:
    void setError(const QString& error);
    void setScanning(bool scanning);
    void setImporting(bool importing);
    void setInspecting(bool inspecting);
    void setDeleting(bool deleting);
    void applyImportedMetadata();
    void applyOverrides();
    void refreshFilteredMods();
    bool saveCache();
    int pluginIndex(const QString& modKey) const;
    bool persistPluginMutation(int index, const QVariantMap& plugin);
    bool pluginMutationAllowed();
    bool setLmlEnabled(const QString& relativePath, bool enabled);
    void saveSafeModeSnapshot();

    ModCatalogStore m_store;
    QString m_databaseFilePath;
    QString m_gamePath;
    QString m_error;
    QString m_scannedAt;
    QVariantList m_mods;
    QVariantList m_filteredMods;
    QString m_searchQuery;
    int m_typeFilter = 0;
    int m_stateFilter = 0;
    QVariantList m_presets;
    QVariantList m_baseMods;
    QVariantList m_files;
    QVariantMap m_overrides;
    bool m_scanning = false;
    bool m_importing = false;
    bool m_inspecting = false;
    bool m_deleting = false;
    QString m_backupLocation;
    QVariantMap m_safeModeSnapshot;
    QVariantList m_importedMods;
    ModPackageService m_packageService;
    QFutureWatcher<QPair<QVariantMap, QString>> m_scanWatcher;
    QFutureWatcher<ModPackageService::ImportResult> m_importWatcher;
    QFutureWatcher<ModDeletionService::Result> m_deleteWatcher;
    QFutureWatcher<ModPackageService::InspectionResult> m_inspectionWatcher;
};
