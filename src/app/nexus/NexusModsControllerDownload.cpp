#include "NexusModsController.h"

#include "NexusSaveMetadata.h"

#include "../dependencies/ArchiveExtractor.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>

namespace {
constexpr auto kApiBase = "https://api.nexusmods.com/v3";
constexpr auto kGameDomain = "reddeadredemption2";
constexpr auto kScriptHookModId = "1472";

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

QString downloadPurpose(bool forDependency, bool forSave) {
    if (forDependency)
        return QStringLiteral("dependency");
    if (forSave)
        return QStringLiteral("save");
    return QStringLiteral("mod");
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

bool NexusModsController::isDownloadQueuedOrActive(const QString& modId,
                                                   const QString& versionId) const {
    if (modId.isEmpty() || versionId.isEmpty())
        return false;
    const auto matches = [&modId, &versionId](const DownloadJob& job) {
        return job.modId == modId && job.versionId == versionId;
    };
    return (m_hasActiveJob && matches(m_activeJob)) ||
           std::any_of(m_pendingJobs.cbegin(), m_pendingJobs.cend(), matches);
}

QVariantMap NexusModsController::downloadedLibraryEntry(const QString& modId,
                                                        const QString& versionId) const {
    if (modId.isEmpty() || versionId.isEmpty())
        return {};
    const QDir dir(downloadLibraryDir());
    for (const QVariant& value : std::as_const(m_libraryEntries)) {
        const QVariantMap entry = value.toMap();
        if (entry.value(QStringLiteral("state")).toString() != QStringLiteral("downloaded") ||
            entry.value(QStringLiteral("modId")).toString() != modId ||
            entry.value(QStringLiteral("versionId")).toString() != versionId)
            continue;
        const QString path = entry.value(QStringLiteral("path")).toString();
        if (!path.isEmpty() && QFileInfo::exists(dir.filePath(path)))
            return entry;
    }
    return {};
}

void NexusModsController::downloadFileVersion(const QVariantMap& version) {
    const auto plainError = [this](const QString& message) {
        m_downloadError = message;
        emit downloadStateChanged();
    };
    if (m_apiKey.isEmpty()) {
        plainError(
            QStringLiteral("Add your Nexus API key at the top of Discovery before downloading."));
        return;
    }
    if (!m_detailActive || !m_downloadStaging.isValid()) {
        plainError(QStringLiteral("Select a Nexus mod and a game folder before downloading."));
        return;
    }

    const QString versionId = version.value("gameScopedId").toString();
    const QString fileId = version.value("fileId").toString();
    static const QRegularExpression numericId(QStringLiteral("^[0-9]+$"));
    if (!numericId.match(versionId).hasMatch() || !numericId.match(fileId).hasMatch()) {
        plainError(QStringLiteral("Nexus did not provide a valid file version ID."));
        return;
    }
    if (isDownloadQueuedOrActive(m_detailGameScopedId, versionId)) {
        emit downloadNotice(
            QStringLiteral("This file is already downloading or queued in Downloads."), QString{});
        return;
    }
    const QVariantMap existingEntry = downloadedLibraryEntry(m_detailGameScopedId, versionId);
    if (!existingEntry.isEmpty()) {
        emit downloadNotice(
            QStringLiteral("This file is already downloaded · review it in Downloads."),
            existingEntry.value(QStringLiteral("id")).toString());
        return;
    }

    DownloadJob job;
    job.modId = m_detailGameScopedId;
    job.versionId = versionId;
    job.fileId = fileId;
    job.sourceUrl = m_selectedPageUrl;
    job.version = version;
    job.forDependency = false;
    job.forSave = NexusSaveMetadata::hasSaveGameTag(m_detail);
    job.name = version.value("name").toString().trimmed();
    if (job.name.isEmpty())
        job.name = version.value("fileName").toString().trimmed();
    if (job.name.isEmpty())
        job.name = QStringLiteral("Nexus version %1").arg(versionId);
    enqueueDownload(job);
}

void NexusModsController::beginDownload(const QString& modId, const QString& versionId,
                                        const QString& fileId, const QVariantMap& version,
                                        const QString& sourceUrl, bool forDependency,
                                        const QString& nxmKey, const QString& nxmExpires,
                                        bool forSave) {
    static const QRegularExpression numericId(QStringLiteral("^[0-9]+$"));
    // The file group ID is only known for downloads started in Discovery. A
    // browser NXM link identifies the file version, which is all the
    // download-link request needs, so an empty fileId is accepted.
    if (!numericId.match(modId).hasMatch() || !numericId.match(versionId).hasMatch() ||
        (!fileId.isEmpty() && !numericId.match(fileId).hasMatch())) {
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
    m_downloadMetadata = {{"modId", modId},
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
                          {"purpose", downloadPurpose(forDependency, forSave)}};
    m_downloadForDependency = forDependency;
    m_downloadForSave = forSave && !forDependency;
    m_downloadActive = true;
    emit downloadStateChanged();
    requestDownloadLink(nxmKey, nxmExpires);
}

void NexusModsController::downloadScriptHook() {
    if (m_apiKey.isEmpty()) {
        m_downloadError =
            QStringLiteral("Add your Nexus API key at the top of Discovery before downloading.");
        emit downloadStateChanged();
        return;
    }
    if (!m_downloadStaging.isValid()) {
        m_downloadError = QStringLiteral("Could not prepare temporary storage for this package.");
        emit downloadStateChanged();
        return;
    }

    DownloadJob job;
    job.forDependency = true;
    job.scriptHook = true;
    job.name = QStringLiteral("ScriptHook RDR2");
    enqueueDownload(job);
}

void NexusModsController::startScriptHookResolution() {
    ++m_downloadRequestId;
    m_downloadRetryCount = 0;
    m_downloadReceived = 0;
    m_downloadTotal = 0;
    m_downloadError.clear();
    m_downloadWriteError.clear();
    m_downloadPath.clear();
    m_downloadMetadata = {{"purpose", QStringLiteral("dependency")}};
    m_downloadForDependency = true;
    m_downloadForSave = false;
    m_downloadActive = true;
    emit downloadStateChanged();

    const int requestId = m_downloadRequestId;
    QNetworkReply* reply = m_network.get(
        apiRequest(QStringLiteral("/games/%1/mods/%2")
                       .arg(QLatin1String(kGameDomain), QLatin1String(kScriptHookModId))));
    m_dependencyDetailReply = reply;
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, requestId] { finishScriptHookDetail(reply, requestId); });
}

void NexusModsController::startNxmTitleResolution() {
    ++m_downloadRequestId;
    m_downloadRetryCount = 0;
    m_downloadReceived = 0;
    m_downloadTotal = 0;
    m_downloadError.clear();
    m_downloadWriteError.clear();
    m_downloadPath.clear();
    m_downloadMetadata = {{QStringLiteral("modId"), m_activeJob.modId},
                          {QStringLiteral("versionId"), m_activeJob.versionId},
                          {QStringLiteral("fileName"), m_activeJob.name},
                          {QStringLiteral("sourceUrl"), m_activeJob.sourceUrl},
                          {QStringLiteral("purpose"), QStringLiteral("mod")}};
    m_downloadForDependency = false;
    m_downloadForSave = false;
    m_downloadActive = true;
    emit downloadStateChanged();

    const int requestId = m_downloadRequestId;
    QNetworkReply* reply = m_network.get(apiRequest(
        QStringLiteral("/games/%1/mods/%2").arg(QLatin1String(kGameDomain), m_activeJob.modId)));
    m_nxmTitleReply = reply;
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, requestId] { finishNxmTitleResolution(reply, requestId); });
}

void NexusModsController::finishNxmTitleResolution(QNetworkReply* reply, int requestId) {
    const QByteArray payload = reply->readAll();
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const auto networkError = reply->error();
    reply->deleteLater();
    if (requestId != m_downloadRequestId)
        return;
    m_nxmTitleReply = nullptr;

    // The title is only a label: whatever the lookup returned, the download
    // itself proceeds, keeping the "Nexus mod <id>" placeholder on failure.
    if (networkError == QNetworkReply::NoError && statusCode < 400) {
        const QJsonDocument document = QJsonDocument::fromJson(payload);
        const QJsonObject data = document.object().value("data").toObject();
        const QString title = data.value("name").toString().trimmed();
        if (!title.isEmpty()) {
            m_activeJob.name = title;
            m_activeJob.version.insert(QStringLiteral("name"), title);
        }
        if (NexusSaveMetadata::hasSaveGameTag(data))
            m_activeJob.forSave = true;
    }
    beginDownload(m_activeJob.modId, m_activeJob.versionId, m_activeJob.fileId, m_activeJob.version,
                  m_activeJob.sourceUrl, m_activeJob.forDependency, m_activeJob.nxmKey,
                  m_activeJob.nxmExpires, m_activeJob.forSave);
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

    // Mod 1472 is the ScriptHook V2 listing; prefer a ScriptHook-named file
    // group over the listing's main file.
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
    beginDownload(QLatin1String(kScriptHookModId), chosen.value("gameScopedId").toString(),
                  chosen.value("fileId").toString(), chosen,
                  QStringLiteral("https://www.nexusmods.com/%1/mods/%2")
                      .arg(QLatin1String(kGameDomain), QLatin1String(kScriptHookModId)),
                  true);
}

bool NexusModsController::handleNxmUrl(const QString& rawUrl) {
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
    const bool waitingForLink = m_downloadActive && m_waitingForNxm;
    const QString expectedModId =
        waitingForLink ? m_downloadMetadata.value("modId").toString() : QString{};
    const QString expectedFileId =
        waitingForLink ? m_downloadMetadata.value("versionId").toString() : QString{};
    const qsizetype modsIndex = path.indexOf(QStringLiteral("mods"));
    const qsizetype filesIndex = path.indexOf(QStringLiteral("files"));
    const QString receivedModId = modsIndex >= 0 && modsIndex + 1 < path.size()
                                      ? path.at(modsIndex + 1)
                                      : QStringLiteral("missing");
    const QString receivedFileId = filesIndex >= 0 && filesIndex + 1 < path.size()
                                       ? path.at(filesIndex + 1)
                                       : QStringLiteral("missing");
    static const QRegularExpression numericId(QStringLiteral("^[0-9]+$"));
    QStringList reasons;
    if (url.scheme() != QStringLiteral("nxm"))
        reasons.append(QStringLiteral("scheme"));
    if (!gameDomain.isEmpty() && gameDomain != QLatin1String(kGameDomain))
        reasons.append(QStringLiteral("game domain"));
    if (modsIndex < 0 || filesIndex <= modsIndex)
        reasons.append(QStringLiteral("route"));
    if (!numericId.match(receivedModId).hasMatch())
        reasons.append(QStringLiteral("mod ID"));
    if (!numericId.match(receivedFileId).hasMatch())
        reasons.append(QStringLiteral("file ID"));
    if (!reasons.isEmpty()) {
        const QString safeGameDomain =
            gameDomain.isEmpty() ? QStringLiteral("<missing>") : gameDomain;
        const QString safePath = url.path().isEmpty() ? QStringLiteral("<missing>") : url.path();
        const QString message =
            waitingForLink
                ? QStringLiteral("Nexus link rejected (%1). Game/path %2/%3; received mod/file "
                                 "%4/%5, expected %6/%7.")
                      .arg(reasons.join(QStringLiteral(", ")), safeGameDomain, safePath,
                           receivedModId, receivedFileId, expectedModId, expectedFileId)
                : QStringLiteral("Nexus link rejected (%1). Game/path %2/%3; received mod/file "
                                 "%4/%5.")
                      .arg(reasons.join(QStringLiteral(", ")), safeGameDomain, safePath,
                           receivedModId, receivedFileId);
        qWarning("NXM link rejected: %s", qPrintable(message));
        emit nxmLinkHandled(message);
        return false;
    }

    const QString key = query.queryItemValue(QStringLiteral("key"));
    if (key.isEmpty() || !expiresOk || expires <= QDateTime::currentSecsSinceEpoch()) {
        qWarning("NXM link rejected: missing or expired authorization");
        emit nxmLinkHandled(QStringLiteral(
            "Nexus sent a missing or expired authorization. Start the download again."));
        return false;
    }

    // A download started in Satchel is waiting for exactly this link.
    if (waitingForLink && receivedModId == expectedModId && receivedFileId == expectedFileId) {
        qInfo("NXM link accepted for waiting download: mod %s file %s", qPrintable(receivedModId),
              qPrintable(receivedFileId));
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

    // Otherwise the link carries everything needed to download on its own:
    // the user clicked Mod Manager Download in their browser without first
    // starting the download in Satchel. Start (or queue) it directly instead
    // of rejecting it.
    if (!m_downloadStaging.isValid()) {
        emit nxmLinkHandled(
            QStringLiteral("Could not prepare temporary storage for this package."));
        return false;
    }
    if (isDownloadQueuedOrActive(receivedModId, receivedFileId)) {
        emit downloadNotice(
            QStringLiteral("This download is already in progress. Check Downloads to follow it."),
            QString{});
        return true;
    }
    const QVariantMap existingEntry = downloadedLibraryEntry(receivedModId, receivedFileId);
    if (!existingEntry.isEmpty()) {
        emit downloadNotice(QStringLiteral("This file is already downloaded in Downloads. Review "
                                           "or install it from the library."),
                            existingEntry.value(QStringLiteral("id")).toString());
        return true;
    }

    const bool startsNow = !m_downloadActive && m_pendingJobs.isEmpty();
    DownloadJob job;
    job.modId = receivedModId;
    job.versionId = receivedFileId;
    job.sourceUrl = QStringLiteral("https://www.nexusmods.com/%1/mods/%2")
                        .arg(QLatin1String(kGameDomain), receivedModId);
    job.name = QStringLiteral("Nexus mod %1").arg(receivedModId);
    job.version = {{QStringLiteral("name"), job.name}};
    job.nxmKey = key;
    job.nxmExpires = QString::number(expires);
    // An NXM link carries only IDs, so the mod title is looked up when the
    // job starts; until then the queue shows the "Nexus mod <id>" placeholder.
    job.nxmTitlePending = true;
    qInfo("NXM link accepted: mod %s file %s", qPrintable(receivedModId),
          qPrintable(receivedFileId));
    enqueueDownload(job);
    emit nxmLinkHandled(
        QStringLiteral("Nexus link received · download %1.")
            .arg(startsNow ? QStringLiteral("starting") : QStringLiteral("queued")));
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
    if (m_nxmTitleReply) {
        m_nxmTitleReply->abort();
        m_nxmTitleReply->deleteLater();
        m_nxmTitleReply = nullptr;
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
    failActiveJob(QStringLiteral("Download cancelled."));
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
    QVariantMap metadata = m_downloadMetadata;
    const bool forDependency = m_downloadForDependency;
    bool forSave = m_downloadForSave;
    if (!forDependency && !forSave && m_activeJob.nxmTitlePending) {
        QString inspectError;
        if (ArchiveExtractor::containsFileWithPrefix(stagedPath, QStringLiteral("SRDR3"),
                                                     inspectError)) {
            forSave = true;
            metadata.insert(QStringLiteral("purpose"), QStringLiteral("save"));
        }
    }
    const auto [libraryPath, libraryEntryId] = moveDownloadToLibrary(stagedPath, metadata);
    const bool movedToLibrary = !libraryPath.isEmpty();
    QVariantMap finalMetadata = metadata;
    if (movedToLibrary) {
        finalMetadata.insert(QStringLiteral("libraryId"), libraryEntryId);
        finalMetadata.insert(QStringLiteral("sizeBytes"), QFileInfo(libraryPath).size());
    }
    m_downloadActive = false;
    m_downloadForDependency = false;
    m_downloadForSave = false;
    m_downloadError.clear();
    m_downloadPath.clear();
    m_downloadWriteError.clear();
    m_downloadReceived = 0;
    m_downloadTotal = 0;
    m_hasActiveJob = false;
    m_activeJob = {};
    emit downloadStateChanged();
    if (forDependency)
        emit dependencyArchiveDownloaded(movedToLibrary ? libraryPath : stagedPath, finalMetadata);
    else if (forSave)
        emit saveReady(movedToLibrary ? libraryPath : stagedPath, finalMetadata);
    else
        emit packageReady(movedToLibrary ? libraryPath : stagedPath, finalMetadata);
    startNextDownload();
}

void NexusModsController::setDownloadError(const QString& message) {
    if (m_downloadFile) {
        m_downloadFile->cancelWriting();
        m_downloadFile.reset();
    }
    failActiveJob(message);
}

void NexusModsController::failActiveJob(const QString& message) {
    if (m_hasActiveJob)
        recordFailedLibraryEntry(message);
    m_downloadActive = false;
    m_downloadForDependency = false;
    m_downloadForSave = false;
    m_waitingForNxm = false;
    m_downloadError = message;
    m_downloadPath.clear();
    m_downloadReceived = 0;
    m_downloadTotal = 0;
    m_hasActiveJob = false;
    m_activeJob = {};
    emit downloadStateChanged();
    startNextDownload();
}

void NexusModsController::enqueueDownload(const DownloadJob& job) {
    DownloadJob queued = job;
    queued.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (!m_downloadActive && m_pendingJobs.isEmpty())
        startJob(queued);
    else
        m_pendingJobs.append(queued);
    emit downloadStateChanged();
}

void NexusModsController::startNextDownload() {
    if (m_downloadActive || m_pendingJobs.isEmpty())
        return;
    DownloadJob next = m_pendingJobs.takeFirst();
    startJob(next);
}

void NexusModsController::startJob(const DownloadJob& job) {
    m_activeJob = job;
    m_hasActiveJob = true;
    m_downloadError.clear();
    if (job.scriptHook) {
        startScriptHookResolution();
        return;
    }
    if (job.nxmTitlePending) {
        startNxmTitleResolution();
        return;
    }
    beginDownload(job.modId, job.versionId, job.fileId, job.version, job.sourceUrl,
                  job.forDependency, job.nxmKey, job.nxmExpires, job.forSave);
}

QVariantMap NexusModsController::jobEntry(const DownloadJob& job, const QString& state) const {
    const bool active = m_hasActiveJob && job.id == m_activeJob.id;
    return {{"id", job.id},
            {"name", job.name.isEmpty() ? job.version.value("name").toString() : job.name},
            {"version", job.version.value("version")},
            {"fileGroupName", job.version.value("fileGroupName")},
            {"purpose", downloadPurpose(job.forDependency, job.forSave)},
            {"state", state},
            {"progress", active ? downloadProgress() : 0.0},
            {"receivedBytes", active ? m_downloadReceived : 0},
            {"totalBytes", active ? m_downloadTotal : 0},
            {"error", active ? m_downloadError : QString{}}};
}

QVariantList NexusModsController::downloadQueue() const {
    QVariantList result;
    if (m_hasActiveJob) {
        const QString state = m_waitingForNxm ? QStringLiteral("waiting")
                              : (m_downloadReply || m_downloadLinkReply)
                                  ? QStringLiteral("downloading")
                                  : QStringLiteral("preparing");
        result.append(jobEntry(m_activeJob, state));
    }
    for (const DownloadJob& job : std::as_const(m_pendingJobs))
        result.append(jobEntry(job, QStringLiteral("queued")));
    return result;
}

bool NexusModsController::dependencyDownloadPending() const {
    if (m_hasActiveJob && m_activeJob.forDependency)
        return true;
    return std::any_of(m_pendingJobs.cbegin(), m_pendingJobs.cend(),
                       [](const DownloadJob& job) { return job.forDependency; });
}

void NexusModsController::cancelQueuedDownload(const QString& jobId) {
    const qsizetype before = m_pendingJobs.size();
    m_pendingJobs.removeIf([&jobId](const DownloadJob& job) { return job.id == jobId; });
    if (m_pendingJobs.size() != before)
        emit downloadStateChanged();
}

QString NexusModsController::downloadLibraryDir() const {
    QString override = qEnvironmentVariable("SATCHEL_DOWNLOAD_LIBRARY_DIR");
    if (!override.isEmpty())
        return override;
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
        .filePath(QStringLiteral("downloads"));
}

void NexusModsController::loadDownloadLibrary() {
    QDir().mkpath(downloadLibraryDir());
    m_libraryEntries = m_libraryStore.load();
    const QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    const QString mode =
        settings.value(QStringLiteral("Downloads/archiveCleanupMode"), QStringLiteral("confirm"))
            .toString();
    if (mode == QStringLiteral("confirm") || mode == QStringLiteral("always") ||
        mode == QStringLiteral("never"))
        m_archiveCleanupMode = mode;
    // Older builds recorded save downloads as mod packages. Reclassify any
    // already-downloaded archive that clearly contains an RDR 2 save file.
    bool migrated = false;
    const QDir library(downloadLibraryDir());
    for (QVariant& value : m_libraryEntries) {
        QVariantMap entry = value.toMap();
        if (entry.value(QStringLiteral("state")).toString() != QStringLiteral("downloaded") ||
            entry.value(QStringLiteral("purpose")).toString() != QStringLiteral("mod"))
            continue;
        const QString path = entry.value(QStringLiteral("path")).toString();
        if (path.isEmpty() || !QFileInfo::exists(library.filePath(path)))
            continue;
        QString inspectError;
        if (!ArchiveExtractor::containsFileWithPrefix(library.filePath(path),
                                                      QStringLiteral("SRDR3"), inspectError))
            continue;
        entry.insert(QStringLiteral("purpose"), QStringLiteral("save"));
        value = entry;
        migrated = true;
    }
    if (migrated)
        saveDownloadLibrary();
}

QString NexusModsController::archiveCleanupMode() const { return m_archiveCleanupMode; }

void NexusModsController::setArchiveCleanupMode(const QString& mode) {
    if (mode != QStringLiteral("confirm") && mode != QStringLiteral("always") &&
        mode != QStringLiteral("never"))
        return;
    if (m_archiveCleanupMode == mode)
        return;
    m_archiveCleanupMode = mode;
    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    settings.setValue(QStringLiteral("Downloads/archiveCleanupMode"), mode);
    settings.sync();
    emit downloadStateChanged();
}

void NexusModsController::saveDownloadLibrary() const { m_libraryStore.save(m_libraryEntries); }

std::pair<QString, QString>
NexusModsController::moveDownloadToLibrary(const QString& stagedPath, const QVariantMap& metadata) {
    const QString suffix = QFileInfo(stagedPath).suffix();
    if (suffix.isEmpty())
        return {};
    const QDir dir(downloadLibraryDir());
    if (!dir.mkpath(dir.absolutePath()))
        return {};
    QString base = metadata.value(QStringLiteral("fileName")).toString().trimmed();
    if (base.isEmpty())
        base = m_activeJob.name;
    if (base.endsWith(QLatin1Char('.') + suffix, Qt::CaseInsensitive))
        base.chop(suffix.size() + 1);
    for (QChar& character : base) {
        if (QStringLiteral("\\/:*?\"<>|").contains(character))
            character = QLatin1Char('_');
    }
    base = base.trimmed();
    while (base.endsWith(QLatin1Char('.')))
        base.chop(1);
    if (base.isEmpty())
        base = QStringLiteral("nexus-package");
    QString finalName = base + QLatin1Char('.') + suffix;
    int counter = 2;
    while (QFileInfo::exists(dir.filePath(finalName))) {
        finalName = QStringLiteral("%1 (%2).%3").arg(base).arg(counter++).arg(suffix);
    }
    const QString destination = dir.filePath(finalName);
    if (!QFile::rename(stagedPath, destination)) {
        if (!QFile::copy(stagedPath, destination))
            return {};
        QFile::remove(stagedPath);
    }
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_libraryEntries.append(
        QVariantMap{{"id", id},
                    {"path", finalName},
                    {"fileName", metadata.value(QStringLiteral("fileName")).toString()},
                    {"version", metadata.value("version")},
                    {"fileGroupName", metadata.value("fileGroupName")},
                    {"modId", metadata.value("modId")},
                    {"fileId", metadata.value("fileId")},
                    {"versionId", metadata.value("versionId")},
                    {"uploadedAt", metadata.value("uploadedAt")},
                    {"sourceUrl", metadata.value("sourceUrl")},
                    {"purpose", metadata.value("purpose")},
                    {"isUpdate", metadata.value("isUpdate")},
                    {"updateModName", metadata.value("updateModName")},
                    {"updateTarget", metadata.value("updateTarget")},
                    {"scriptHook", m_activeJob.scriptHook},
                    {"state", QStringLiteral("downloaded")},
                    {"installed", false},
                    {"error", QString{}},
                    {"sizeBytes", QFileInfo(destination).size()},
                    {"downloadedAt", QDateTime::currentDateTime().toString(Qt::ISODate)}});
    saveDownloadLibrary();
    return {destination, id};
}

void NexusModsController::recordFailedLibraryEntry(const QString& message) {
    const QVariantMap& metadata = m_downloadMetadata;
    m_libraryEntries.append(QVariantMap{
        {"id", QUuid::createUuid().toString(QUuid::WithoutBraces)},
        {"path", QString{}},
        {"fileName", metadata.value(QStringLiteral("fileName")).toString()},
        {"version", metadata.value("version")},
        {"fileGroupName", metadata.value("fileGroupName")},
        {"modId", metadata.value("modId").toString().isEmpty() ? m_activeJob.modId
                                                               : metadata.value("modId")},
        {"fileId", metadata.value("fileId").toString().isEmpty() ? m_activeJob.fileId
                                                                 : metadata.value("fileId")},
        {"versionId", metadata.value("versionId").toString().isEmpty()
                          ? m_activeJob.versionId
                          : metadata.value("versionId")},
        {"uploadedAt", metadata.value("uploadedAt")},
        {"sourceUrl", metadata.value("sourceUrl").toString().isEmpty()
                          ? m_activeJob.sourceUrl
                          : metadata.value("sourceUrl")},
        {"purpose", downloadPurpose(m_activeJob.forDependency, m_activeJob.forSave)},
        {"isUpdate", metadata.value("isUpdate")},
        {"updateModName", metadata.value("updateModName")},
        {"updateTarget", metadata.value("updateTarget")},
        {"scriptHook", m_activeJob.scriptHook},
        {"state", QStringLiteral("failed")},
        {"error", message},
        {"name", m_activeJob.name},
        {"sizeBytes", 0},
        {"downloadedAt", QDateTime::currentDateTime().toString(Qt::ISODate)}});
    saveDownloadLibrary();
}

QVariantMap NexusModsController::libraryMetadata(const QVariantMap& entry) const {
    return {{"id", entry.value("id")},
            {"libraryId", entry.value("id")},
            {"modId", entry.value("modId")},
            {"fileId", entry.value("fileId")},
            {"versionId", entry.value("versionId")},
            {"version", entry.value("version")},
            {"fileName", entry.value("fileName")},
            {"fileGroupName", entry.value("fileGroupName")},
            {"uploadedAt", entry.value("uploadedAt")},
            {"isUpdate", entry.value("isUpdate")},
            {"updateModName", entry.value("updateModName")},
            {"updateTarget", entry.value("updateTarget")},
            {"sourceUrl", entry.value("sourceUrl")},
            {"purpose", entry.value("purpose")},
            {"sizeBytes", entry.value("sizeBytes")},
            {"name", entry.value("fileName").toString().isEmpty() ? entry.value("name")
                                                                  : entry.value("fileName")}};
}

QVariantList NexusModsController::downloadLibrary() const {
    QVariantList result;
    for (const QVariant& value : std::as_const(m_libraryEntries)) {
        QVariantMap entry = value.toMap();
        const QString path = entry.value("path").toString();
        const bool exists = entry.value("state").toString() == QStringLiteral("downloaded") &&
                            !path.isEmpty() &&
                            QFileInfo::exists(QDir(downloadLibraryDir()).filePath(path));
        entry.insert("exists", exists);
        if (exists)
            entry.insert("sizeBytes", QFileInfo(QDir(downloadLibraryDir()).filePath(path)).size());
        result.append(entry);
    }
    return result;
}

bool NexusModsController::deleteLibraryDownload(const QString& entryId) {
    for (qsizetype index = 0; index < m_libraryEntries.size(); ++index) {
        const QVariantMap entry = m_libraryEntries.at(index).toMap();
        if (entry.value("id").toString() != entryId)
            continue;
        const QString path = entry.value("path").toString();
        if (!path.isEmpty())
            QFile::remove(QDir(downloadLibraryDir()).filePath(path));
        m_libraryEntries.removeAt(index);
        saveDownloadLibrary();
        emit downloadStateChanged();
        return true;
    }
    return false;
}

bool NexusModsController::markLibraryArchiveInstalled(const QString& entryId) {
    if (entryId.isEmpty())
        return false;
    for (QVariant& value : m_libraryEntries) {
        QVariantMap entry = value.toMap();
        if (entry.value("id").toString() != entryId ||
            entry.value("state").toString() != QStringLiteral("downloaded") ||
            entry.value("purpose").toString() == QStringLiteral("dependency"))
            continue;
        if (entry.value("installed").toBool())
            return true;
        entry.insert("installed", true);
        value = entry;
        saveDownloadLibrary();
        emit downloadStateChanged();
        return true;
    }
    return false;
}

QVariantMap NexusModsController::cleanupLibraryArchives(const QVariantList& entryIds) {
    // The caller decides which archives count as installed (it can match
    // installed mods by Nexus IDs); this only deletes the named mod archives.
    QStringList ids;
    ids.reserve(entryIds.size());
    for (const QVariant& entryId : entryIds)
        ids.append(entryId.toString());
    int count = 0;
    qint64 bytes = 0;
    for (qsizetype index = m_libraryEntries.size() - 1; index >= 0; --index) {
        const QVariantMap entry = m_libraryEntries.at(index).toMap();
        const bool deletableModArchive =
            ids.contains(entry.value("id").toString()) &&
            entry.value("state").toString() == QStringLiteral("downloaded") &&
            entry.value("purpose").toString() != QStringLiteral("dependency") &&
            entry.value("purpose").toString() != QStringLiteral("save");
        if (!deletableModArchive)
            continue;
        const QString path = entry.value("path").toString();
        if (!path.isEmpty()) {
            const QString fullPath = QDir(downloadLibraryDir()).filePath(path);
            bytes += QFileInfo(fullPath).size();
            QFile::remove(fullPath);
        }
        m_libraryEntries.removeAt(index);
        ++count;
    }
    if (count > 0) {
        saveDownloadLibrary();
        emit downloadStateChanged();
    }
    return {{QStringLiteral("count"), count}, {QStringLiteral("bytes"), bytes}};
}

void NexusModsController::retryLibraryDownload(const QString& entryId) {
    for (qsizetype index = 0; index < m_libraryEntries.size(); ++index) {
        const QVariantMap entry = m_libraryEntries.at(index).toMap();
        if (entry.value("id").toString() != entryId)
            continue;
        const bool wasFailed = entry.value("state").toString() == QStringLiteral("failed");
        if (wasFailed) {
            m_libraryEntries.removeAt(index);
            saveDownloadLibrary();
        }
        DownloadJob job;
        job.scriptHook = entry.value("scriptHook").toBool();
        job.forDependency = entry.value("purpose").toString() == QStringLiteral("dependency");
        job.forSave = entry.value("purpose").toString() == QStringLiteral("save");
        job.modId = entry.value("modId").toString();
        job.versionId = entry.value("versionId").toString();
        job.fileId = entry.value("fileId").toString();
        job.sourceUrl = entry.value("sourceUrl").toString();
        job.version = libraryMetadata(entry);
        // Entries downloaded from a browser NXM link have no file group ID;
        // re-resolve the title for them in case it was never recorded.
        job.nxmTitlePending = !job.scriptHook && job.fileId.isEmpty() && !job.modId.isEmpty();
        job.name = entry.value("fileName").toString();
        if (job.name.isEmpty())
            job.name = entry.value("name").toString();
        if (job.name.isEmpty() && job.scriptHook)
            job.name = QStringLiteral("ScriptHook RDR2");
        enqueueDownload(job);
        return;
    }
}

void NexusModsController::reviewLibraryDownload(const QString& entryId) {
    for (const QVariant& value : std::as_const(m_libraryEntries)) {
        const QVariantMap entry = value.toMap();
        if (entry.value("id").toString() != entryId ||
            entry.value("state").toString() != QStringLiteral("downloaded"))
            continue;
        const QString path = entry.value("path").toString();
        if (path.isEmpty())
            return;
        const QString fullPath = QDir(downloadLibraryDir()).filePath(path);
        if (!QFileInfo::exists(fullPath))
            return;
        QString purpose = entry.value("purpose").toString();
        if (purpose == QStringLiteral("mod")) {
            QString inspectError;
            if (ArchiveExtractor::containsFileWithPrefix(fullPath, QStringLiteral("SRDR3"),
                                                         inspectError)) {
                purpose = QStringLiteral("save");
                QVariantMap updated = entry;
                updated.insert(QStringLiteral("purpose"), purpose);
                for (QVariant& libraryValue : m_libraryEntries) {
                    if (libraryValue.toMap().value(QStringLiteral("id")).toString() ==
                        entry.value(QStringLiteral("id")).toString()) {
                        libraryValue = updated;
                        break;
                    }
                }
                saveDownloadLibrary();
                emit downloadStateChanged();
            }
        }
        const QVariantMap metadata = libraryMetadata(entry);
        if (purpose == QStringLiteral("dependency"))
            emit dependencyArchiveDownloaded(fullPath, metadata);
        else if (purpose == QStringLiteral("save"))
            emit saveReady(fullPath, metadata);
        else
            emit packageReady(fullPath, metadata);
        return;
    }
}

bool NexusModsController::updatesChecking() const { return m_updatesChecking; }
QString NexusModsController::updatesCheckedAt() const { return m_updatesCheckedAt; }
QString NexusModsController::updatesError() const { return m_updatesError; }
QVariantList NexusModsController::updateResults() const { return m_updateResults; }
int NexusModsController::updatesCheckedCount() const { return m_updatesCheckedCount; }
int NexusModsController::updatesTotalCount() const { return m_updatesTotalCount; }

QVariantMap NexusModsController::nexusUpdateForMod(const QString& modKey) const {
    for (const QVariant& value : std::as_const(m_updateResults)) {
        const QVariantMap result = value.toMap();
        if (result.value("modKey").toString() == modKey &&
            !result.value("availableVersion").toString().isEmpty()) {
            QVariantMap copy = result;
            copy.insert("available", true);
            return copy;
        }
    }
    return {};
}

void NexusModsController::checkForUpdates(const QVariantList& installedMods) {
    if (m_updatesChecking)
        return;
    ++m_updateRequestId;
    m_updateResults.clear();
    m_updatesError.clear();
    m_updatePendingMods.clear();
    static const QRegularExpression numericId(QStringLiteral("^[0-9]+$"));
    for (const QVariant& value : installedMods) {
        const QVariantMap mod = value.toMap();
        const QVariantMap nexus = mod.value("nexus").toMap();
        const QString modId = nexus.value("modId").toString();
        const QString fileId = nexus.value("fileId").toString();
        if (!numericId.match(modId).hasMatch() || !numericId.match(fileId).hasMatch())
            continue;
        m_updatePendingMods.append(QVariantMap{{"key", mod.value("key")},
                                               {"name", mod.value("name")},
                                               {"modId", modId},
                                               {"fileId", fileId},
                                               {"versionId", nexus.value("versionId")},
                                               {"version", nexus.value("version")},
                                               {"uploadedAt", nexus.value("uploadedAt")}});
    }
    m_updatesTotalCount = static_cast<int>(m_updatePendingMods.size());
    m_updatesCheckedCount = 0;
    m_updatesChecking = true;
    emit updatesChanged();
    advanceUpdateCheck();
}

void NexusModsController::cancelUpdateCheck() {
    ++m_updateRequestId;
    if (m_updateDetailReply) {
        m_updateDetailReply->abort();
        m_updateDetailReply->deleteLater();
        m_updateDetailReply = nullptr;
    }
    if (m_updateFilesReply) {
        m_updateFilesReply->abort();
        m_updateFilesReply->deleteLater();
        m_updateFilesReply = nullptr;
    }
    if (m_updateVersionsReply) {
        m_updateVersionsReply->abort();
        m_updateVersionsReply->deleteLater();
        m_updateVersionsReply = nullptr;
    }
    m_updatePendingMods.clear();
    m_updatesChecking = false;
    emit updatesChanged();
}

void NexusModsController::advanceUpdateCheck() {
    if (!m_updatesChecking)
        return;
    if (m_updatePendingMods.isEmpty()) {
        m_updatesChecking = false;
        m_updatesCheckedAt = QDateTime::currentDateTime().toString(Qt::ISODate);
        emit updatesChanged();
        return;
    }
    m_updateCurrent = m_updatePendingMods.takeFirst().toMap();
    const int requestId = m_updateRequestId;
    QNetworkReply* reply = m_network.get(apiRequest(
        QStringLiteral("/games/%1/mods/%2")
            .arg(QString::fromLatin1(kGameDomain), m_updateCurrent.value("modId").toString())));
    m_updateDetailReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, requestId] {
        const QByteArray payload = reply->readAll();
        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString networkMessage = reply->errorString();
        const auto networkError = reply->error();
        reply->deleteLater();
        m_updateDetailReply = nullptr;
        if (requestId != m_updateRequestId || !m_updatesChecking)
            return;
        if (networkError != QNetworkReply::NoError || statusCode >= 400) {
            finishUpdateStepError(displayError(statusCode, networkMessage, !m_apiKey.isEmpty()));
            return;
        }
        const QJsonDocument document = QJsonDocument::fromJson(payload);
        const QString globalModId =
            document.object().value("data").toObject().value("id").toString();
        if (globalModId.isEmpty()) {
            finishUpdateStepError(QStringLiteral("Nexus did not provide mod details."));
            return;
        }
        QNetworkReply* filesReply = m_network.get(
            apiRequest(QStringLiteral("/mods/%1/files").arg(globalModId), m_apiKey.toUtf8()));
        m_updateFilesReply = filesReply;
        connect(filesReply, &QNetworkReply::finished, this, [this, filesReply, requestId] {
            const QByteArray filesPayload = filesReply->readAll();
            const int filesStatus =
                filesReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QString filesMessage = filesReply->errorString();
            const auto filesError = filesReply->error();
            filesReply->deleteLater();
            m_updateFilesReply = nullptr;
            if (requestId != m_updateRequestId || !m_updatesChecking)
                return;
            if (filesError != QNetworkReply::NoError || filesStatus >= 400) {
                finishUpdateStepError(displayError(filesStatus, filesMessage, !m_apiKey.isEmpty()));
                return;
            }
            const QJsonDocument filesDocument = QJsonDocument::fromJson(filesPayload);
            const QJsonArray groups =
                filesDocument.object().value("data").toObject().value("mod_files").toArray();
            QString groupId;
            for (const auto& groupValue : groups) {
                const QVariantMap group = parseFileGroup(groupValue.toObject());
                if (group.value("id").toString() == m_updateCurrent.value("fileId").toString()) {
                    groupId = group.value("id").toString();
                    break;
                }
            }
            if (groupId.isEmpty()) {
                finishUpdateStepError(
                    QStringLiteral("The installed file group is no longer listed on Nexus."));
                return;
            }
            QNetworkReply* versionsReply = m_network.get(apiRequest(
                QStringLiteral("/mod-files/%1/versions").arg(groupId), m_apiKey.toUtf8()));
            m_updateVersionsReply = versionsReply;
            connect(
                versionsReply, &QNetworkReply::finished, this, [this, versionsReply, requestId] {
                    const QByteArray versionsPayload = versionsReply->readAll();
                    const int versionsStatus =
                        versionsReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                    const QString versionsMessage = versionsReply->errorString();
                    const auto versionsError = versionsReply->error();
                    versionsReply->deleteLater();
                    m_updateVersionsReply = nullptr;
                    if (requestId != m_updateRequestId || !m_updatesChecking)
                        return;
                    if (versionsError != QNetworkReply::NoError || versionsStatus >= 400) {
                        finishUpdateStepError(
                            displayError(versionsStatus, versionsMessage, !m_apiKey.isEmpty()));
                        return;
                    }
                    const QJsonDocument versionsDocument = QJsonDocument::fromJson(versionsPayload);
                    QVariantList versions;
                    for (const auto& versionValue : versionsDocument.object()
                                                        .value("data")
                                                        .toObject()
                                                        .value("versions")
                                                        .toArray())
                        versions.append(parseFileVersion(versionValue.toObject()));
                    finishUpdateVersions(versions);
                });
        });
    });
}

void NexusModsController::finishUpdateStepError(const QString& message) {
    ++m_updatesCheckedCount;
    m_updateResults.append(QVariantMap{{"modKey", m_updateCurrent.value("key")},
                                       {"name", m_updateCurrent.value("name")},
                                       {"modId", m_updateCurrent.value("modId")},
                                       {"availableVersion", QString{}},
                                       {"error", message}});
    emit updatesChanged();
    advanceUpdateCheck();
}

void NexusModsController::finishUpdateVersions(const QVariantList& versions) {
    ++m_updatesCheckedCount;
    const QDateTime installedAt =
        QDateTime::fromString(m_updateCurrent.value("uploadedAt").toString(), Qt::ISODate);
    QVariantMap newest;
    QDateTime newestAt;
    for (const QVariant& value : versions) {
        const QVariantMap version = value.toMap();
        if (version.value("fileId").toString() != m_updateCurrent.value("fileId").toString())
            continue;
        const QDateTime candidate =
            QDateTime::fromString(version.value("uploadedAt").toString(), Qt::ISODate);
        if (candidate.isValid() && (!installedAt.isValid() || candidate > installedAt) &&
            (!newestAt.isValid() || candidate > newestAt)) {
            newest = version;
            newestAt = candidate;
        }
    }
    if (!newest.isEmpty() &&
        newest.value("gameScopedId").toString() != m_updateCurrent.value("versionId").toString()) {
        m_updateResults.append(QVariantMap{{"modKey", m_updateCurrent.value("key")},
                                           {"name", m_updateCurrent.value("name")},
                                           {"modId", m_updateCurrent.value("modId")},
                                           {"fileId", m_updateCurrent.value("fileId")},
                                           {"installedVersion", m_updateCurrent.value("version")},
                                           {"availableVersion", newest.value("version")},
                                           {"availableVersionId", newest.value("gameScopedId")},
                                           {"availableUploadedAt", newest.value("uploadedAt")},
                                           {"error", QString{}}});
    }
    emit updatesChanged();
    advanceUpdateCheck();
}
