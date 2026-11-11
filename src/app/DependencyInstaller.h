#pragma once

#include "dependencies/OptiScalerReleaseDownloader.h"

#include <QObject>

class DependencyInstaller final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

  public:
    explicit DependencyInstaller(QObject* parent = nullptr);
    QString error() const;
    Q_INVOKABLE bool installArchive(int tool, const QString& archivePath, const QString& gamePath,
                                    const QString& graphicsApi);
    Q_INVOKABLE void downloadOptiScaler();

  signals:
    void errorChanged();
    void installCompleted(const QString& tool, const QString& backupPath);
    void installFailed(const QString& message);
    void archiveDownloaded(const QString& path);
    void downloadProgress(qint64 received, qint64 total);

  private:
    void setError(const QString& message);

    QString m_error;
    OptiScalerReleaseDownloader m_releaseDownloader;
};
