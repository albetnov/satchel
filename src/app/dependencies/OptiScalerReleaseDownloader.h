#pragma once

#include <QFile>
#include <QNetworkAccessManager>
#include <QObject>

class OptiScalerReleaseDownloader final : public QObject {
    Q_OBJECT

  public:
    explicit OptiScalerReleaseDownloader(QObject* parent = nullptr);
    Q_INVOKABLE void start();
    Q_INVOKABLE void checkLatest();

  signals:
    void archiveReady(const QString& path, const QString& version);
    void latestVersionFound(const QString& version);
    void failed(const QString& message);
    void progress(qint64 received, qint64 total);

  private:
    QNetworkAccessManager m_network;
    QFile m_downloadFile;
};
