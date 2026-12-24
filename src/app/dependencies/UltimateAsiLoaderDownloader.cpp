#include "UltimateAsiLoaderDownloader.h"

#include <QDir>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>

UltimateAsiLoaderDownloader::UltimateAsiLoaderDownloader(QObject* parent) : QObject(parent) {}

void UltimateAsiLoaderDownloader::start() {
    const QString directory =
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/downloads";
    if (!QDir().mkpath(directory)) {
        emit failed("Satchel could not create its download folder.");
        return;
    }
    const QString path = directory + "/dinput8-x64.zip";
    m_downloadFile.setFileName(path);
    if (!m_downloadFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        emit failed("Satchel could not create the Ultimate ASI Loader download file.");
        return;
    }

    QNetworkRequest request(QUrl(QString::fromLatin1(kArchiveUrl)));
    request.setHeader(QNetworkRequest::UserAgentHeader, "Satchel-RDR2-Mod-Manager");
    emit stageChanged("Downloading Ultimate ASI Loader");
    auto* reply = m_network.get(request);
    connect(reply, &QIODevice::readyRead, this, [this, reply] {
        const QByteArray data = reply->readAll();
        if (m_downloadFile.write(data) != data.size())
            reply->abort();
    });
    connect(reply, &QNetworkReply::downloadProgress, this, &UltimateAsiLoaderDownloader::progress);
    connect(reply, &QNetworkReply::finished, this, [this, reply, path] {
        const QByteArray remaining = reply->readAll();
        const bool written =
            m_downloadFile.write(remaining) == remaining.size() && m_downloadFile.flush();
        m_downloadFile.close();
        const auto error = reply->error();
        const QString reason = reply->errorString();
        reply->deleteLater();
        if (error != QNetworkReply::NoError || !written) {
            QFile::remove(path);
            emit failed(
                "Ultimate ASI Loader download failed: " +
                (written ? reason : QStringLiteral("Could not write the archive to disk.")));
            return;
        }
        emit stageChanged("Ultimate ASI Loader downloaded");
        emit archiveReady(path);
    });
}
