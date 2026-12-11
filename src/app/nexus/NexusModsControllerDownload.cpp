#include "NexusModsController.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>

namespace {
constexpr auto kApiBase = "https://api.nexusmods.com/v3";
constexpr auto kGameDomain = "reddeadredemption2";

QNetworkRequest apiRequest(const QString& path, const QByteArray& apiKey = {}) {
    QNetworkRequest request(QUrl(QStringLiteral("%1%2").arg(kApiBase, path)));
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Satchel/%1 (RDR2 mod manager)")
                          .arg(QCoreApplication::applicationVersion()));
    request.setRawHeader("Accept", "application/json");
    if (!apiKey.isEmpty())
        request.setRawHeader("apikey", apiKey);
    request.setTransferTimeout(20000);
    return request;
}

QString displayError(int statusCode, const QString& networkMessage, bool apiKeyWasSent = false) {
    if (statusCode == 429)
        return QStringLiteral("Nexus Mods is rate limiting requests. Wait a moment, then retry.");
    if (statusCode == 401)
        return apiKeyWasSent
                   ? QStringLiteral("Nexus rejected the saved API key. Re-enter your Personal "
                                    "API Key at the top of Discovery.")
                   : QStringLiteral("Nexus rejected the request. Retry in a moment.");
    if (statusCode == 451)
        return QStringLiteral("Nexus requires age verification to show this mod.");
    if (statusCode == 403)
        return QStringLiteral("Nexus Mods restricted this mod or file for this request.");
    if (statusCode == 404)
        return QStringLiteral("Nexus could not find this mod or file. It may have been removed.");
    if (statusCode >= 500)
        return QStringLiteral("Nexus Mods is temporarily unavailable. Try again later.");
    if (statusCode > 0)
        return QStringLiteral("Nexus Mods returned HTTP %1. Try again later.").arg(statusCode);
    return QStringLiteral("Could not reach Nexus Mods: %1").arg(networkMessage);
}

QString archiveSuffix(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QByteArray header = file.read(8);
    if (header.startsWith("PK\x03\x04") || header.startsWith("PK\x05\x06") ||
        header.startsWith("PK\x07\x08"))
        return QStringLiteral(".zip");
    if (header.startsWith("7z\xBC\xAF\x27\x1C"))
        return QStringLiteral(".7z");
    if (header.startsWith("Rar!\x1A\x07\x00") || header.startsWith("Rar!\x1A\x07\x01"))
        return QStringLiteral(".rar");
    return {};
}
} // namespace

void NexusModsController::downloadFileVersion(const QVariantMap& version) {
    if (m_downloadActive)
        return;
    if (m_apiKey.isEmpty()) {
        setDownloadError(
            QStringLiteral("Add your Nexus API key at the top of Discovery before downloading."));
        return;
    }
    if (!m_detailActive || !m_downloadStaging.isValid()) {
        setDownloadError(
            QStringLiteral("Select a Nexus mod and a game folder before downloading."));
        return;
    }

    const QString versionId = version.value("gameScopedId").toString();
    const QString fileId = version.value("fileId").toString();
    static const QRegularExpression numericId(QStringLiteral("^[0-9]+$"));
    if (!numericId.match(versionId).hasMatch() || !numericId.match(fileId).hasMatch()) {
        setDownloadError(QStringLiteral("Nexus did not provide a valid file version ID."));
        return;
    }

    beginDownload(m_detailGameScopedId, versionId, fileId, version, m_selectedPageUrl, false);
}

void NexusModsController::beginDownload(const QString& modId, const QString& versionId,
                                        const QString& fileId, const QVariantMap& version,
                                        const QString& sourceUrl, bool forDependency) {
    static const QRegularExpression numericId(QStringLiteral("^[0-9]+$"));
    if (!numericId.match(modId).hasMatch() || !numericId.match(versionId).hasMatch() ||
        !numericId.match(fileId).hasMatch()) {
        setDownloadError(QStringLiteral("Nexus did not provide a valid file version ID."));
        return;
    }

    ++m_downloadRequestId;
    m_downloadRetryCount = 0;
    m_downloadReceived = 0;
    m_downloadTotal = 0;
    m_downloadError.clear();
    m_downloadWriteError.clear();
    QString fileName = version.value("name").toString().trimmed();
    if (fileName.isEmpty())
        fileName = version.value("fileName").toString().trimmed();
    if (fileName.isEmpty())
        fileName = QStringLiteral("Nexus version %1").arg(versionId);
    m_downloadPath =
        QDir(m_downloadStaging.path())
            .filePath(QUuid::createUuid().toString(QUuid::WithoutBraces) + ".download");
    m_downloadMetadata = {
        {"modId", modId},
        {"fileId", fileId},
        {"versionId", versionId},
        {"version", version.value("version")},
        {"fileName", fileName},
        {"fileGroupName", version.value("fileGroupName")},
        {"uploadedAt", version.value("uploadedAt")},
        {"isUpdate", version.value("isUpdate").toBool()},
        {"updateModName", version.value("updateModName")},
        {"updateTarget", version.value("updateTarget")},
        {"sourceUrl", sourceUrl},
        {"purpose", forDependency ? QStringLiteral("dependency") : QStringLiteral("mod")}};
    m_downloadForDependency = forDependency;
    m_downloadActive = true;
    emit downloadStateChanged();
    requestDownloadLink();
}

void NexusModsController::downloadScriptHook() {
    if (m_downloadActive)
        return;
    if (m_apiKey.isEmpty()) {
        setDownloadError(
            QStringLiteral("Add your Nexus API key at the top of Discovery before downloading."));
        return;
    }
    if (!m_downloadStaging.isValid()) {
        setDownloadError(QStringLiteral("Could not prepare temporary storage for this package."));
        return;
    }

    ++m_downloadRequestId;
    m_downloadRetryCount = 0;
    m_downloadReceived = 0;
    m_downloadTotal = 0;
    m_downloadError.clear();
    m_downloadWriteError.clear();
    m_downloadPath.clear();
    m_downloadMetadata = {{"purpose", QStringLiteral("dependency")}};
    m_downloadForDependency = true;
    m_downloadActive = true;
    emit downloadStateChanged();

    const int requestId = m_downloadRequestId;
    QNetworkReply* reply = m_network.get(
        apiRequest(QStringLiteral("/games/%1/mods/233").arg(QLatin1String(kGameDomain))));
    m_dependencyDetailReply = reply;
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, requestId] { finishScriptHookDetail(reply, requestId); });
}

void NexusModsController::finishScriptHookDetail(QNetworkReply* reply, int requestId) {
    const QByteArray payload = reply->readAll();
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const auto networkError = reply->error();
    const QString networkMessage = reply->errorString();
    reply->deleteLater();
    if (requestId != m_downloadRequestId)
        return;
    m_dependencyDetailReply = nullptr;

    if (networkError != QNetworkReply::NoError || statusCode >= 400) {
        setDownloadError(displayError(statusCode, networkMessage, true));
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    const QString globalModId = document.object().value("data").toObject().value("id").toString();
    if (parseError.error != QJsonParseError::NoError || !document.isObject() ||
        globalModId.isEmpty()) {
        setDownloadError(
            QStringLiteral("Nexus did not provide ScriptHook file details. Try again."));
        return;
    }

    QNetworkReply* fileReply = m_network.get(
        apiRequest(QStringLiteral("/mods/%1/files").arg(globalModId), m_apiKey.toUtf8()));
    m_dependencyFilesReply = fileReply;
    connect(fileReply, &QNetworkReply::finished, this,
            [this, fileReply, requestId] { finishScriptHookFiles(fileReply, requestId); });
}

void NexusModsController::finishScriptHookFiles(QNetworkReply* reply, int requestId) {
    const QByteArray payload = reply->readAll();
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const auto networkError = reply->error();
    const QString networkMessage = reply->errorString();
    reply->deleteLater();
    if (requestId != m_downloadRequestId)
        return;
    m_dependencyFilesReply = nullptr;

    if (networkError != QNetworkReply::NoError || statusCode >= 400) {
        setDownloadError(displayError(statusCode, networkMessage, true));
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    const QJsonValue fileGroupsValue =
        document.object().value("data").toObject().value("mod_files");
    if (parseError.error != QJsonParseError::NoError || !document.isObject() ||
        !fileGroupsValue.isArray()) {
        setDownloadError(QStringLiteral("Nexus Mods returned an unreadable ScriptHook file list."));
        return;
    }

    // Mod 233 is the Rampage Trainer listing; ScriptHookRDR2 is uploaded as
    // one of its file groups, so prefer a ScriptHook-named group over the
    // listing's main file.
    const auto groupTier = [](const QVariantMap& group) {
        const QString name = group.value("name").toString();
        const bool active = group.value("isActive").toBool();
        if (active && name.contains(QStringLiteral("scripthook"), Qt::CaseInsensitive))
            return 0;
        if (active && name.contains(QStringLiteral("main"), Qt::CaseInsensitive))
            return 1;
        if (active)
            return 2;
        return 3;
    };
    QVariantMap chosen;
    int chosenTier = 4;
    for (const auto& value : fileGroupsValue.toArray()) {
        if (!value.isObject())
            continue;
        const QVariantMap group = parseFileGroup(value.toObject());
        const int tier = groupTier(group);
        if (tier < chosenTier) {
            chosen = group;
            chosenTier = tier;
        }
    }
    if (chosen.isEmpty() || chosen.value("id").toString().isEmpty()) {
        setDownloadError(QStringLiteral("Nexus did not provide a ScriptHook file group."));
        return;
    }
    m_dependencyFileGroupName = chosen.value("name").toString();

    QNetworkReply* versionsReply = m_network.get(
        apiRequest(QStringLiteral("/mod-files/%1/versions").arg(chosen.value("id").toString()),
                   m_apiKey.toUtf8()));
    m_dependencyVersionsReply = versionsReply;
    connect(versionsReply, &QNetworkReply::finished, this, [this, versionsReply, requestId] {
        finishScriptHookVersions(versionsReply, requestId);
    });
}

void NexusModsController::finishScriptHookVersions(QNetworkReply* reply, int requestId) {
    const QByteArray payload = reply->readAll();
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const auto networkError = reply->error();
    const QString networkMessage = reply->errorString();
    reply->deleteLater();
    if (requestId != m_downloadRequestId)
        return;
    m_dependencyVersionsReply = nullptr;

    if (networkError != QNetworkReply::NoError || statusCode >= 400) {
        setDownloadError(displayError(statusCode, networkMessage, true));
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    const QJsonArray versionsValue =
        document.object().value("data").toObject().value("versions").toArray();
    if (parseError.error != QJsonParseError::NoError || !document.isObject() ||
        versionsValue.isEmpty()) {
        setDownloadError(
            QStringLiteral("Nexus did not provide a ScriptHook file version. Try again."));
        return;
    }

    QVariantMap chosen;
    for (const auto& value : versionsValue) {
        if (!value.isObject())
            continue;
        const QVariantMap version = parseFileVersion(value.toObject());
        if (chosen.isEmpty() || version.value("isPrimary").toBool()) {
            chosen = version;
            if (version.value("isPrimary").toBool())
                break;
        } else if (version.value("uploadedAt").toString() > chosen.value("uploadedAt").toString()) {
            chosen = version;
        }
    }
    if (chosen.isEmpty()) {
        setDownloadError(
            QStringLiteral("Nexus did not provide a ScriptHook file version. Try again."));
        return;
    }
    chosen.insert(QStringLiteral("fileGroupName"), m_dependencyFileGroupName);
    beginDownload(QStringLiteral("233"), chosen.value("gameScopedId").toString(),
                  chosen.value("fileId").toString(), chosen,
                  QStringLiteral("https://www.nexusmods.com/reddeadredemption2/mods/233"), true);
}

bool NexusModsController::handleNxmUrl(const QString& rawUrl) {
    if (!m_downloadActive || !m_waitingForNxm) {
        emit nxmLinkHandled(
            QStringLiteral("No Nexus download is waiting for this link. Start the download in "
                           "Satchel, then click Mod Manager Download again."));
        return false;
    }

    QString normalizedUrl = rawUrl.trimmed();
    const qsizetype schemeStart =
        normalizedUrl.indexOf(QStringLiteral("nxm://"), 0, Qt::CaseInsensitive);
    if (schemeStart >= 0)
        normalizedUrl = normalizedUrl.sliced(schemeStart);
    const QUrl url(normalizedUrl);
    QString gameDomain = url.host().toLower();
    QStringList path = url.path().split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (gameDomain.isEmpty() && !path.isEmpty() && path.first() == QLatin1String(kGameDomain)) {
        gameDomain = path.takeFirst();
    }
    const QUrlQuery query(url);
    bool expiresOk = false;
    const qint64 expires = query.queryItemValue(QStringLiteral("expires")).toLongLong(&expiresOk);
    const QString expectedModId = m_downloadMetadata.value("modId").toString();
    const QString expectedFileId = m_downloadMetadata.value("versionId").toString();
    const qsizetype modsIndex = path.indexOf(QStringLiteral("mods"));
    const qsizetype filesIndex = path.indexOf(QStringLiteral("files"));
    const QString receivedModId = modsIndex >= 0 && modsIndex + 1 < path.size()
                                      ? path.at(modsIndex + 1)
                                      : QStringLiteral("missing");
    const QString receivedFileId = filesIndex >= 0 && filesIndex + 1 < path.size()
                                       ? path.at(filesIndex + 1)
                                       : QStringLiteral("missing");
    QStringList reasons;
    if (url.scheme() != QStringLiteral("nxm"))
        reasons.append(QStringLiteral("scheme"));
    if (!gameDomain.isEmpty() && gameDomain != QLatin1String(kGameDomain))
        reasons.append(QStringLiteral("game domain"));
    if (modsIndex < 0 || filesIndex <= modsIndex)
        reasons.append(QStringLiteral("route"));
    if (receivedModId != expectedModId)
        reasons.append(QStringLiteral("mod ID"));
    if (receivedFileId != expectedFileId)
        reasons.append(QStringLiteral("file ID"));
    if (!reasons.isEmpty()) {
        const QString safeGameDomain =
            gameDomain.isEmpty() ? QStringLiteral("<missing>") : gameDomain;
        const QString safePath = url.path().isEmpty() ? QStringLiteral("<missing>") : url.path();
        const QString message =
            QStringLiteral("Nexus link rejected (%1). Game/path %2/%3; received mod/file %4/%5, "
                           "expected %6/%7.")
                .arg(reasons.join(QStringLiteral(", ")), safeGameDomain, safePath, receivedModId,
                     receivedFileId, expectedModId, expectedFileId);
        setDownloadError(message);
        emit nxmLinkHandled(message);
        return false;
    }

    const QString key = query.queryItemValue(QStringLiteral("key"));
    if (key.isEmpty() || !expiresOk || expires <= QDateTime::currentSecsSinceEpoch()) {
        const QString message = QStringLiteral(
            "Nexus sent a missing or expired authorization. Start the download again.");
        setDownloadError(message);
        emit nxmLinkHandled(message);
        return false;
    }

    emit nxmLinkHandled(QStringLiteral("Nexus link received · download starting."));
    m_waitingForNxm = false;
    m_downloadRetryCount = 0;
    m_downloadError.clear();
    m_downloadReceived = 0;
    m_downloadTotal = 0;
    emit downloadStateChanged();
    requestDownloadLink(key, QString::number(expires));
    return true;
}

void NexusModsController::cancelDownload() {
    if (!m_downloadActive)
        return;
    ++m_downloadRequestId;
    if (m_downloadLinkReply) {
        m_downloadLinkReply->abort();
        m_downloadLinkReply->deleteLater();
        m_downloadLinkReply = nullptr;
    }
    if (m_downloadReply) {
        m_downloadReply->abort();
        m_downloadReply->deleteLater();
        m_downloadReply = nullptr;
    }
    if (m_dependencyDetailReply) {
        m_dependencyDetailReply->abort();
        m_dependencyDetailReply->deleteLater();
        m_dependencyDetailReply = nullptr;
    }
    if (m_dependencyFilesReply) {
        m_dependencyFilesReply->abort();
        m_dependencyFilesReply->deleteLater();
        m_dependencyFilesReply = nullptr;
    }
    if (m_dependencyVersionsReply) {
        m_dependencyVersionsReply->abort();
        m_dependencyVersionsReply->deleteLater();
        m_dependencyVersionsReply = nullptr;
    }
    if (m_downloadFile) {
        m_downloadFile->cancelWriting();
        m_downloadFile.reset();
    }
    m_downloadActive = false;
    m_downloadForDependency = false;
    m_waitingForNxm = false;
    m_downloadPath.clear();
    m_downloadReceived = 0;
    m_downloadTotal = 0;
    emit downloadStateChanged();
}

void NexusModsController::requestDownloadLink(const QString& key, const QString& expires) {
    const QString versionId = m_downloadMetadata.value("versionId").toString();
    const QString path = QStringLiteral("/games/%1/mod-file-versions/%2/download-link")
                             .arg(QLatin1String(kGameDomain), versionId);
    QString requestPath = path;
    if (!key.isEmpty() && !expires.isEmpty()) {
        QUrl url(QStringLiteral("https://api.nexusmods.com/v3%1").arg(path));
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("key"), key);
        query.addQueryItem(QStringLiteral("expires"), expires);
        url.setQuery(query);
        requestPath = url.toString(QUrl::FullyEncoded)
                          .mid(QStringLiteral("https://api.nexusmods.com/v3").size());
    }
    QNetworkRequest request = apiRequest(requestPath, m_apiKey.toUtf8());
    request.setRawHeader("Application-Name", "Satchel");
    request.setRawHeader("Application-Version", QCoreApplication::applicationVersion().toUtf8());
    QNetworkReply* reply = m_network.get(request);
    m_downloadLinkReply = reply;
    const int requestId = m_downloadRequestId;
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, requestId] { finishDownloadLinkRequest(reply, requestId); });
}

void NexusModsController::finishDownloadLinkRequest(QNetworkReply* reply, int downloadRequestId) {
    const QByteArray payload = reply->readAll();
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const auto networkError = reply->error();
    const QString networkMessage = reply->errorString();
    reply->deleteLater();
    if (downloadRequestId != m_downloadRequestId)
        return;
    m_downloadLinkReply = nullptr;

    if (networkError != QNetworkReply::NoError || statusCode >= 400) {
        QString message = displayError(statusCode, networkMessage, true);
        if (statusCode == 403 && m_downloadRetryCount == 0) {
            ++m_downloadRetryCount;
            QUrl page(m_downloadMetadata.value("sourceUrl").toString());
            QUrlQuery query(page);
            query.addQueryItem(QStringLiteral("tab"), QStringLiteral("files"));
            query.addQueryItem(QStringLiteral("file_id"),
                               m_downloadMetadata.value("versionId").toString());
            query.addQueryItem(QStringLiteral("nmm"), QStringLiteral("1"));
            page.setQuery(query);
            m_waitingForNxm = true;
            m_downloadError = QStringLiteral(
                "Nexus needs website authorization for this download. In the opened file page, "
                "click Mod Manager Download to continue in Satchel.");
            QDesktopServices::openUrl(page);
            emit downloadStateChanged();
            return;
        }
        if (statusCode == 400 || statusCode == 403 || statusCode == 410) {
            message = QStringLiteral(
                "Nexus refused this in-app download. The file may need authorization through the "
                "Nexus website or may be restricted. You can open Nexus to download it there.");
        }
        setDownloadError(message);
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    const QJsonArray links = document.object().value("data").toObject().value("links").toArray();
    if (parseError.error != QJsonParseError::NoError || links.isEmpty() ||
        !links.at(0).isObject()) {
        setDownloadError(QStringLiteral("Nexus did not return a usable download link. Try again."));
        return;
    }
    const QUrl url(links.at(0).toObject().value("url").toString());
    if (url.scheme() != QStringLiteral("https") || url.host().isEmpty() ||
        !url.userInfo().isEmpty()) {
        setDownloadError(QStringLiteral("Nexus returned an unsafe download link."));
        return;
    }
    startArchiveDownload(url);
}

void NexusModsController::startArchiveDownload(const QUrl& url) {
    m_downloadFile = std::make_unique<QSaveFile>(m_downloadPath);
    if (!m_downloadFile->open(QIODevice::WriteOnly)) {
        m_downloadFile.reset();
        setDownloadError(QStringLiteral("Could not prepare temporary storage for this package."));
        return;
    }

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Satchel/%1 (RDR2 mod manager)")
                          .arg(QCoreApplication::applicationVersion()));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(0);
    QNetworkReply* reply = m_network.get(request);
    m_downloadReply = reply;
    const int requestId = m_downloadRequestId;
    connect(reply, &QIODevice::readyRead, this, [this, requestId] {
        if (requestId == m_downloadRequestId)
            writeDownloadData();
    });
    connect(reply, &QNetworkReply::downloadProgress, this,
            [this, requestId](qint64 received, qint64 total) {
                if (requestId != m_downloadRequestId)
                    return;
                m_downloadReceived = received;
                m_downloadTotal = total;
                emit downloadStateChanged();
            });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, requestId] { finishArchiveDownload(reply, requestId); });
}

void NexusModsController::writeDownloadData() {
    if (!m_downloadReply || !m_downloadFile)
        return;
    const QByteArray chunk = m_downloadReply->readAll();
    if (!chunk.isEmpty() && m_downloadFile->write(chunk) != chunk.size()) {
        m_downloadWriteError = QStringLiteral("Could not write the downloaded package to staging.");
        m_downloadReply->abort();
    }
}

void NexusModsController::finishArchiveDownload(QNetworkReply* reply, int downloadRequestId) {
    writeDownloadData();
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const auto networkError = reply->error();
    const QString networkMessage = reply->errorString();
    reply->deleteLater();
    if (downloadRequestId != m_downloadRequestId)
        return;
    m_downloadReply = nullptr;

    if ((statusCode == 403 || statusCode == 410) && m_downloadRetryCount == 0) {
        ++m_downloadRetryCount;
        if (m_downloadFile) {
            m_downloadFile->cancelWriting();
            m_downloadFile.reset();
        }
        m_downloadReceived = 0;
        m_downloadTotal = 0;
        emit downloadStateChanged();
        requestDownloadLink();
        return;
    }
    if (!m_downloadWriteError.isEmpty()) {
        if (m_downloadFile)
            m_downloadFile->cancelWriting();
        m_downloadFile.reset();
        setDownloadError(m_downloadWriteError);
        m_downloadWriteError.clear();
        return;
    }
    if (networkError != QNetworkReply::NoError || statusCode >= 400) {
        if (m_downloadFile)
            m_downloadFile->cancelWriting();
        m_downloadFile.reset();
        QString message = displayError(statusCode, networkMessage);
        if (statusCode == 403 || statusCode == 410)
            message = QStringLiteral("Nexus's temporary download link expired or was refused. "
                                     "Request a new link or download the archive on Nexus.");
        setDownloadError(message);
        return;
    }
    if (!m_downloadFile || !m_downloadFile->commit()) {
        if (m_downloadFile)
            m_downloadFile->cancelWriting();
        m_downloadFile.reset();
        setDownloadError(QStringLiteral("Could not finish saving the downloaded package."));
        return;
    }
    m_downloadFile.reset();
    const QString suffix = archiveSuffix(m_downloadPath);
    if (suffix.isEmpty()) {
        QFile::remove(m_downloadPath);
        setDownloadError(QStringLiteral(
            "Nexus returned a file that is not a supported ZIP, 7z, or RAR archive."));
        return;
    }
    const QString stagedPath = QFileInfo(m_downloadPath)
                                   .dir()
                                   .filePath(QFileInfo(m_downloadPath).completeBaseName() + suffix);
    if (!QFile::rename(m_downloadPath, stagedPath)) {
        QFile::remove(m_downloadPath);
        setDownloadError(QStringLiteral("Could not prepare the downloaded archive for review."));
        return;
    }
    const QVariantMap metadata = m_downloadMetadata;
    const bool forDependency = m_downloadForDependency;
    m_downloadActive = false;
    m_downloadForDependency = false;
    m_downloadError.clear();
    m_downloadPath.clear();
    m_downloadWriteError.clear();
    emit downloadStateChanged();
    if (forDependency)
        emit dependencyArchiveDownloaded(stagedPath, metadata);
    else
        emit packageReady(stagedPath, metadata);
}

void NexusModsController::setDownloadError(const QString& message) {
    if (m_downloadFile) {
        m_downloadFile->cancelWriting();
        m_downloadFile.reset();
    }
    m_downloadActive = false;
    m_downloadForDependency = false;
    m_waitingForNxm = false;
    m_downloadError = message;
    m_downloadPath.clear();
    emit downloadStateChanged();
}
