#pragma once

#include "DependencyInstallPlan.h"
#include "OptiScalerReleaseDownloader.h"
#include "UltimateAsiLoaderDownloader.h"

#include <QFutureWatcher>
#include <QObject>
#include <QString>

class AppDatabase;

class DependencyInstaller final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(bool downloading READ downloading NOTIFY stateChanged)
    Q_PROPERTY(QString downloadStage READ downloadStage NOTIFY stateChanged)
    Q_PROPERTY(int activeTool READ activeTool NOTIFY stateChanged)
    Q_PROPERTY(QString operationGamePath READ operationGamePath NOTIFY stateChanged)
    Q_PROPERTY(QString optiScalerUpdateStatus READ optiScalerUpdateStatus NOTIFY updateStateChanged)
    Q_PROPERTY(
        QString optiScalerLatestVersion READ optiScalerLatestVersion NOTIFY updateStateChanged)
    Q_PROPERTY(
        bool optiScalerUpdateAvailable READ optiScalerUpdateAvailable NOTIFY updateStateChanged)
    Q_PROPERTY(
        bool checkingOptiScalerUpdate READ checkingOptiScalerUpdate NOTIFY updateStateChanged)
    Q_PROPERTY(QString installNotice READ installNotice NOTIFY installNoticeChanged)

  public:
    explicit DependencyInstaller(QObject* parent = nullptr);
    ~DependencyInstaller() override;
    QString error() const;
    bool busy() const;
    bool downloading() const;
    QString downloadStage() const;
    int activeTool() const;
    QString operationGamePath() const;
    QString optiScalerUpdateStatus() const;
    QString optiScalerLatestVersion() const;
    bool optiScalerUpdateAvailable() const;
    bool checkingOptiScalerUpdate() const;
    QString installNotice() const;
    void setDatabase(AppDatabase* database);
    Q_INVOKABLE void installArchive(int tool, const QString& archivePath, const QString& gamePath,
                                    const QString& graphicsApi, const QString& releaseVersion = {},
                                    const QString& optiPatcherPath = {});
    Q_INVOKABLE void downloadOptiScaler(const QString& graphicsApi);
    Q_INVOKABLE void downloadUltimateAsiLoader();
    Q_INVOKABLE void checkOptiScalerUpdate(const QString& installedVersion);

  signals:
    void errorChanged();
    void installNoticeChanged();
    void stateChanged();
    void updateStateChanged();
    void installCompleted(const QString& tool, const QString& backupPath);
    void installFailed(const QString& message);
    void archiveDownloaded(const QString& path, const QString& version,
                           const QString& optiPatcherPath);
    void downloadProgress(qint64 received, qint64 total);

  private:
    void setError(const QString& message);
    void setInstallNotice(const QString& notice);

    struct InstallResult {
        bool success = false;
        QString error;
        QString backupPath;
        QString notice;
    };
    struct InstallRequest {
        DependencyKind kind;
        QString archivePath;
        QString gamePath;
        GraphicsApi graphicsApi;
        QString backupRoot;
        QString releaseVersion;
        QString optiPatcherPath;
    };
    static InstallResult performInstall(const InstallRequest& request);
    void finishOperation();

    QString m_error;
    QString m_installNotice;
    AppDatabase* m_database = nullptr;
    QString m_operationReleaseVersion;
    QString m_installedOptiScalerVersion;
    QString m_latestOptiScalerVersion;
    QString m_updateCheckError;
    bool m_busy = false;
    bool m_downloading = false;
    QString m_downloadStage;
    bool m_checkingOptiScalerUpdate = false;
    bool m_optiScalerUpdateAvailable = false;
    int m_activeTool = -1;
    QString m_operationGamePath;
    QFutureWatcher<InstallResult> m_installWatcher;
    OptiScalerReleaseDownloader m_releaseDownloader;
    UltimateAsiLoaderDownloader m_asiLoaderDownloader;
};
