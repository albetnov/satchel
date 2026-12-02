#pragma once

#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QVariantMap>
#include <memory>

class ModPackageService final {
  public:
    struct InspectionResult {
        QVariantMap preview;
        QString stagedPath;
        QString sourcePath;
        QStringList files;
    };
    struct ImportResult {
        bool success = false;
        QString error;
        QString backupPath;
        QVariantMap mod;
    };
    struct ImportRequest {
        QString gamePath;
        QString stagedPath;
        QString target;
        QString name;
        QString sourceName;
        QString backupPath;
        bool hasLmlRoot = false;
        QString lmlFolder;
        QStringList lmlFolders;
        QStringList includedFiles;
        QVariantMap sourceMetadata;
    };

    static InspectionResult inspect(const QString& path, const QString& stagePath);
    static bool hasLmlRoot(const QStringList& files);
    static bool hasRootAsi(const QStringList& files);
    static int lmlFolderCount(const QStringList& files);
    static bool hasMixedLayout(const QStringList& files);
    static QStringList lmlFolders(const QStringList& files);
    static QString suggestedTarget(const QStringList& files, bool topAsi, bool lmlEvidence);
    static QString lmlFolder(const QStringList& files);
    static QString firstFolder(const QStringList& files);
    static QStringList folders(const QStringList& files);
    static QString lmlFolderNameInPath(const QString& path);
    static QString suggestedName(const QStringList& files);
    static QString pathForTarget(const QString& file, const QString& target, bool hasLmlRoot,
                                 const QString& lmlFolder);
    static QString pathForMixedTarget(const QString& file, const QString& modName,
                                      const QString& lmlFolder);
    static QStringList destinationsForTarget(const QString& file, const QString& target,
                                             const QString& modName, bool hasLmlRoot,
                                             const QString& lmlFolder,
                                             const QStringList& lmlFolders);
    static ImportResult install(const ImportRequest& request);

    QString beginInspection();
    void acceptInspection(const InspectionResult& result);
    void clearInspection();
    bool hasInspection() const;
    bool matchesSource(const QString& sourcePath) const;
    QString stagedPackage() const;
    QString packageRoot() const;
    QString selectedPackageFolder() const;
    QString selectedLmlFolder() const;
    QStringList packageRootFiles() const;
    QStringList packageFiles() const;
    QStringList includedPackageFiles() const;
    bool setPackageFileIncluded(const QString& relativePath, bool included);
    QVariantMap readPackageText(const QString& relativePath) const;
    QVariantMap inspectFolder(const QString& sourcePath, const QString& relativeFolder);
    QVariantMap previewTarget(const QString& gamePath, const QString& target,
                              const QString& modName) const;

  private:
    QString m_stagedPackage;
    QString m_packageStageRoot;
    QString m_selectedPackageFolder;
    QString m_selectedLmlFolder;
    QString m_inspectedSourcePath;
    QStringList m_packageRootFiles;
    QStringList m_packageFiles;
    QStringList m_includedPackageFiles;
    std::unique_ptr<QTemporaryDir> m_staging;
};
