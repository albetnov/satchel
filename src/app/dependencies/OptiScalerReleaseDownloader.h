#pragma once

#include <QFile>
#include <QNetworkAccessManager>
#include <QObject>

class OptiScalerReleaseDownloader final : public QObject {
    Q_OBJECT

  public:
    explicit OptiScalerReleaseDownloader(QObject* parent = nullptr);
    Q_INVOKABLE void start(bool fetchOptiPatcher);
    Q_INVOKABLE void checkLatest();

  signals:
    void archiveReady(const QString& path, const QString& version, const QString& optiPatcherPath);
    void stageChanged(const QString& stage);
    void latestVersionFound(const QString& version);
    void failed(const QString& message);
    void progress(qint64 received, qint64 total);

  private:
    QNetworkAccessManager m_network;
    QFile m_downloadFile;
    QFile m_patcherFile;
};
