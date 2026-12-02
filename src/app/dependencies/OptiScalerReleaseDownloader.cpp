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

void OptiScalerReleaseDownloader::start(bool fetchOptiPatcher) {
    emit stageChanged("Checking the latest OptiScaler release");
    const QUrl apiUrl("https://api.github.com/repos/optiscaler/OptiScaler/releases/latest");
    QNetworkRequest request(apiUrl);
    request.setHeader(QNetworkRequest::UserAgentHeader, "Satchel-RDR2-Mod-Manager");
    request.setRawHeader("Accept", "application/vnd.github+json");
    auto* reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, fetchOptiPatcher] {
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
        emit stageChanged("Downloading OptiScaler package");
        auto* downloadReply = m_network.get(downloadRequest);
        connect(downloadReply, &QIODevice::readyRead, this, [this, downloadReply] {
            const QByteArray data = downloadReply->readAll();
            if (m_downloadFile.write(data) != data.size())
                downloadReply->abort();
        });
        connect(downloadReply, &QNetworkReply::downloadProgress, this,
                &OptiScalerReleaseDownloader::progress);
        connect(
            downloadReply, &QNetworkReply::finished, this,
            [this, downloadReply, path, version, directory, fetchOptiPatcher] {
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
                if (!fetchOptiPatcher) {
                    emit stageChanged("OptiScaler package downloaded");
                    emit archiveReady(path, version, {});
                    return;
                }
                const QString patcherPath = directory + "/OptiPatcher.asi";
                m_patcherFile.setFileName(patcherPath);
                if (!m_patcherFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    emit failed("Could not create the OptiPatcher download file.");
                    return;
                }
                const QUrl patcherUrl("https://github.com/optiscaler/OptiPatcher/releases/download/"
                                      "rolling/OptiPatcher.asi");
                QNetworkRequest patcherRequest(patcherUrl);
                patcherRequest.setHeader(QNetworkRequest::UserAgentHeader,
                                         "Satchel-RDR2-Mod-Manager");
                emit stageChanged("Downloading OptiPatcher");
                auto* patcherReply = m_network.get(patcherRequest);
                connect(patcherReply, &QIODevice::readyRead, this, [this, patcherReply] {
                    const QByteArray data = patcherReply->readAll();
                    if (m_patcherFile.write(data) != data.size())
                        patcherReply->abort();
                });
                connect(patcherReply, &QNetworkReply::finished, this,
                        [this, patcherReply, path, version, patcherPath] {
                            const QByteArray remaining = patcherReply->readAll();
                            const bool written =
                                m_patcherFile.write(remaining) == remaining.size() &&
                                m_patcherFile.flush();
                            m_patcherFile.close();
                            const auto error = patcherReply->error();
                            const QString reason = patcherReply->errorString();
                            patcherReply->deleteLater();
                            if (error != QNetworkReply::NoError || !written ||
                                QFileInfo(patcherPath).size() == 0) {
                                QFile::remove(patcherPath);
                                emit failed("OptiPatcher download failed: " + reason);
                                return;
                            }
                            emit stageChanged("OptiScaler and OptiPatcher downloaded");
                            emit archiveReady(path, version, patcherPath);
                        });
            });
    });
}
