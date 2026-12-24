#pragma once

#include <QFile>
#include <QNetworkAccessManager>
#include <QObject>

class UltimateAsiLoaderDownloader final : public QObject {
    Q_OBJECT

  public:
    static constexpr const char* kArchiveUrl =
        "https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/download/"
        "x64-latest/dinput8-x64.zip";

    explicit UltimateAsiLoaderDownloader(QObject* parent = nullptr);
    Q_INVOKABLE void start();

  signals:
    void archiveReady(const QString& path);
    void stageChanged(const QString& stage);
    void progress(qint64 received, qint64 total);
    void failed(const QString& message);

  private:
    QNetworkAccessManager m_network;
    QFile m_downloadFile;
};
