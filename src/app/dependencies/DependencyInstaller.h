#pragma once

#include "DependencyInstallPlan.h"
#include "OptiScalerReleaseDownloader.h"

#include <QFutureWatcher>
#include <QObject>

class DependencyInstaller final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(bool downloading READ downloading NOTIFY stateChanged)
    Q_PROPERTY(int activeTool READ activeTool NOTIFY stateChanged)
    Q_PROPERTY(QString operationGamePath READ operationGamePath NOTIFY stateChanged)

  public:
    explicit DependencyInstaller(QObject* parent = nullptr);
    ~DependencyInstaller() override;
    QString error() const;
    bool busy() const;
    bool downloading() const;
    int activeTool() const;
    QString operationGamePath() const;
    Q_INVOKABLE void installArchive(int tool, const QString& archivePath, const QString& gamePath,
                                    const QString& graphicsApi);
    Q_INVOKABLE void downloadOptiScaler();

  signals:
    void errorChanged();
    void stateChanged();
    void installCompleted(const QString& tool, const QString& backupPath);
    void installFailed(const QString& message);
    void archiveDownloaded(const QString& path);
    void downloadProgress(qint64 received, qint64 total);

  private:
    void setError(const QString& message);

    struct InstallResult {
        bool success = false;
        QString error;
        QString backupPath;
    };
    struct InstallRequest {
        DependencyKind kind;
        QString archivePath;
        QString gamePath;
        GraphicsApi graphicsApi;
        QString backupRoot;
    };
    static InstallResult performInstall(const InstallRequest& request);
    void finishOperation();

    QString m_error;
    bool m_busy = false;
    bool m_downloading = false;
    int m_activeTool = -1;
    QString m_operationGamePath;
    QFutureWatcher<InstallResult> m_installWatcher;
    OptiScalerReleaseDownloader m_releaseDownloader;
};
