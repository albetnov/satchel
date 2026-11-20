#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QVariantList>
#include <QVariantMap>
#include <memory>

class ModController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList mods READ mods NOTIFY scanResultChanged)
    Q_PROPERTY(QVariantList candidateFiles READ candidateFiles NOTIFY scanResultChanged)
    Q_PROPERTY(QString scannedAt READ scannedAt NOTIFY scanResultChanged)
    Q_PROPERTY(QString gamePath READ gamePath WRITE setGamePath NOTIFY gamePathChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(bool importing READ importing NOTIFY importingChanged)
    Q_PROPERTY(bool inspecting READ inspecting NOTIFY inspectingChanged)
    Q_PROPERTY(bool deleting READ deleting NOTIFY deletingChanged)
    Q_PROPERTY(QString backupLocation READ backupLocation NOTIFY backupLocationChanged)

  public:
    explicit ModController(QString settingsFilePath, QObject* parent = nullptr);
    ~ModController() override;

    QVariantList mods() const;
    QVariantList candidateFiles() const;
    QString scannedAt() const;
    QString gamePath() const;
    void setGamePath(const QString& path);
    QString error() const;
    bool scanning() const;
    bool importing() const;
    bool inspecting() const;
    bool deleting() const;
    QString backupLocation() const;

    Q_INVOKABLE bool hasSavedScan(const QString& path) const;
    Q_INVOKABLE void scanAsync(const QString& path);
    Q_INVOKABLE bool renameMod(const QString& modKey, const QString& name);
    Q_INVOKABLE bool resetModName(const QString& modKey);
    Q_INVOKABLE bool deleteMod(const QString& modKey, const QStringList& associatedFiles);
    Q_INVOKABLE bool setModEnabled(const QString& modKey, bool enabled);
    Q_INVOKABLE bool setModComponentEnabled(const QString& modKey, const QString& componentKey,
                                            bool enabled);
    Q_INVOKABLE bool associateFile(const QString& modKey, const QString& kind,
                                   const QString& relativePath);
    Q_INVOKABLE void clearAssociation(const QString& modKey, const QString& kind);
    Q_INVOKABLE QVariantMap inspectPackage(const QString& sourcePath, const QString& target,
                                           const QString& modName);
    Q_INVOKABLE void inspectPackageAsync(const QString& sourcePath);
    Q_INVOKABLE QVariantMap inspectPackageFolder(const QString& sourcePath,
                                                 const QString& relativeFolder);
    Q_INVOKABLE bool selectPackageLmlFolder(const QString& sourcePath, const QString& folderName);
    Q_INVOKABLE QVariantMap previewTarget(const QString& target, const QString& modName) const;
    Q_INVOKABLE void importPackage(const QString& sourcePath, const QString& target,
                                   const QString& modName);

  signals:
    void scanResultChanged();
    void gamePathChanged();
    void errorChanged();
    void scanningChanged();
    void importingChanged();
    void inspectingChanged();
    void deletingChanged();
    void backupLocationChanged();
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
    void saveCache();
    bool setLmlEnabled(const QString& relativePath, bool enabled);

    QString m_settingsFilePath;
    QString m_gamePath;
    QString m_error;
    QString m_scannedAt;
    QVariantList m_mods;
    QVariantList m_baseMods;
    QVariantList m_files;
    QVariantMap m_overrides;
    bool m_scanning = false;
    bool m_importing = false;
    bool m_inspecting = false;
    bool m_deleting = false;
    QString m_backupLocation;
    QString m_stagedPackage;
    QString m_packageStageRoot;
    QString m_selectedPackageFolder;
    QString m_selectedLmlWrapper;
    QString m_inspectedSourcePath;
    QStringList m_packageRootFiles;
    QStringList m_packageFiles;
    std::unique_ptr<QTemporaryDir> m_staging;
    QVariantList m_importedMods;
    QFutureWatcher<QPair<QVariantMap, QString>> m_scanWatcher;
    struct ImportResult {
        bool success = false;
        QString error;
        QString backupPath;
        QVariantMap mod;
    };
    QFutureWatcher<ImportResult> m_importWatcher;
    struct DeleteResult {
        bool success = false;
        bool changed = false;
        bool targetRemoved = false;
        QString error;
        QString modKey;
        QString targetPath;
        QStringList removedFiles;
        QStringList removedFolders;
    };
    QFutureWatcher<DeleteResult> m_deleteWatcher;
    struct InspectionResult {
        QVariantMap preview;
        QString stagedPath;
        QString sourcePath;
        QStringList files;
    };
    QFutureWatcher<InspectionResult> m_inspectionWatcher;
};
