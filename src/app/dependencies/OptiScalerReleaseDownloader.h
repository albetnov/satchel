#pragma once

#include <QFile>
#include <QNetworkAccessManager>
#include <QObject>

class OptiScalerReleaseDownloader final : public QObject {
    Q_OBJECT

  public:
    explicit OptiScalerReleaseDownloader(QObject* parent = nullptr);
    Q_INVOKABLE void start();

  signals:
    void archiveReady(const QString& path);
    void failed(const QString& message);
    void progress(qint64 received, qint64 total);

  private:
    QNetworkAccessManager m_network;
    QFile m_downloadFile;
};
