#include "OptiScalerReleaseDownloader.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>

OptiScalerReleaseDownloader::OptiScalerReleaseDownloader(QObject* parent) : QObject(parent) {}

void OptiScalerReleaseDownloader::checkLatest() {
    const QUrl apiUrl("https://api.github.com/repos/optiscaler/OptiScaler/releases/latest");
    QNetworkRequest request(apiUrl);
    request.setHeader(QNetworkRequest::UserAgentHeader, "Satchel-RDR2-Mod-Manager");
    request.setRawHeader("Accept", "application/vnd.github+json");
    auto* reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        const QByteArray response = reply->readAll();
        const auto networkError = reply->error();
        const QString errorText = reply->errorString();
        reply->deleteLater();
        if (networkError != QNetworkReply::NoError) {
            emit failed("GitHub release lookup failed: " + errorText);
            return;
        }
        const QString version =
            QJsonDocument::fromJson(response).object().value("tag_name").toString().trimmed();
        if (version.isEmpty()) {
            emit failed("GitHub did not return an OptiScaler release version.");
            return;
        }
        emit latestVersionFound(version);
    });
}

void OptiScalerReleaseDownloader::start() {
    const QUrl apiUrl("https://api.github.com/repos/optiscaler/OptiScaler/releases/latest");
    QNetworkRequest request(apiUrl);
    request.setHeader(QNetworkRequest::UserAgentHeader, "Satchel-RDR2-Mod-Manager");
    request.setRawHeader("Accept", "application/vnd.github+json");
    auto* reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        const QByteArray response = reply->readAll();
        const auto networkError = reply->error();
        const QString errorText = reply->errorString();
        reply->deleteLater();
        if (networkError != QNetworkReply::NoError) {
            emit failed("GitHub release lookup failed: " + errorText);
            return;
        }

        const QJsonObject release = QJsonDocument::fromJson(response).object();
        const QString version = release.value("tag_name").toString().trimmed();
        if (version.isEmpty()) {
            emit failed("GitHub did not return an OptiScaler release version.");
            return;
        }
        const QJsonArray assets = release.value("assets").toArray();
        QJsonObject chosen;
        for (const auto& value : assets) {
            const QJsonObject asset = value.toObject();
            const QString lowerName = asset.value("name").toString().toLower();
            if (!lowerName.endsWith(".zip") && !lowerName.endsWith(".7z"))
                continue;
            if (chosen.isEmpty() || lowerName.endsWith(".zip"))
                chosen = asset;
            if (lowerName.endsWith(".zip") && lowerName.contains("optiscaler"))
                break;
        }

        const QUrl downloadUrl(chosen.value("browser_download_url").toString());
        const QString fileName = QFileInfo(chosen.value("name").toString()).fileName();
        if (!downloadUrl.isValid() || downloadUrl.host() != "github.com" || fileName.isEmpty()) {
            emit failed("No downloadable OptiScaler ZIP or 7Z asset was found in the latest GitHub "
                        "release.");
            return;
        }

        const QString directory =
            QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/downloads";
        if (!QDir().mkpath(directory)) {
            emit failed("Satchel could not create its download folder.");
            return;
        }
        const QString path = directory + "/" + fileName;
        m_downloadFile.setFileName(path);
        if (!m_downloadFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            emit failed("Satchel could not create the OptiScaler download file.");
            return;
        }

        QNetworkRequest downloadRequest(downloadUrl);
        downloadRequest.setHeader(QNetworkRequest::UserAgentHeader, "Satchel-RDR2-Mod-Manager");
        auto* downloadReply = m_network.get(downloadRequest);
        connect(downloadReply, &QIODevice::readyRead, this, [this, downloadReply] {
            const QByteArray data = downloadReply->readAll();
            if (m_downloadFile.write(data) != data.size())
                downloadReply->abort();
        });
        connect(downloadReply, &QNetworkReply::downloadProgress, this,
                &OptiScalerReleaseDownloader::progress);
        connect(
            downloadReply, &QNetworkReply::finished, this, [this, downloadReply, path, version] {
                const QByteArray remaining = downloadReply->readAll();
                const bool written =
                    m_downloadFile.write(remaining) == remaining.size() && m_downloadFile.flush();
                m_downloadFile.close();
                const auto error = downloadReply->error();
                const QString reason = downloadReply->errorString();
                downloadReply->deleteLater();
                if (error != QNetworkReply::NoError || !written) {
                    QFile::remove(path);
                    emit failed("OptiScaler download failed: " +
                                (written ? reason
                                         : QStringLiteral("Could not write the archive to disk.")));
                    return;
                }
                emit archiveReady(path, version);
            });
    });
}
