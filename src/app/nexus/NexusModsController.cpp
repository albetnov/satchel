#include "NexusModsController.h"

#include <QCoreApplication>
#include <QDateTime>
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
#include <QTextDocument>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>

namespace {
constexpr auto kApiBase = "https://api.nexusmods.com/v3";
constexpr auto kGameDomain = "reddeadredemption2";

QString authorName(const QJsonValue& value) {
    if (value.isObject())
        return value.toObject().value("name").toString();
    return value.toString();
}

QString categoryName(const QJsonValue& value) {
    return value.isObject() ? value.toObject().value("name").toString() : value.toString();
}

QString readDotEnvApiKey(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};

    while (!file.atEnd()) {
        QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        if (line.startsWith(QStringLiteral("export ")))
            line.remove(0, 7);

        const qsizetype separator = line.indexOf(QLatin1Char('='));
        if (separator < 0 ||
            line.first(separator).trimmed() != QStringLiteral("NEXUS_MODS_API_KEY"))
            continue;

        QString value = line.sliced(separator + 1).trimmed();
        if (value.size() >= 2 &&
            ((value.startsWith(QLatin1Char('"')) && value.endsWith(QLatin1Char('"'))) ||
             (value.startsWith(QLatin1Char('\'')) && value.endsWith(QLatin1Char('\''))))) {
            value = value.sliced(1, value.size() - 2);
        } else {
            for (qsizetype index = 1; index < value.size(); ++index) {
                if (value.at(index) == QLatin1Char('#') && value.at(index - 1).isSpace()) {
                    value.truncate(index);
                    value = value.trimmed();
                    break;
                }
            }
        }
        if (!value.isEmpty())
            return value;
    }
    return {};
}

QString nexusApiKey() {
    QString environmentKey = qEnvironmentVariable("NEXUS_MODS_API_KEY").trimmed();
    if (!environmentKey.isEmpty())
        return environmentKey;

    const QStringList envFiles{
        QDir::current().filePath(QStringLiteral(".env")),
        QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(QStringLiteral("../.env"))};
    for (const QString& path : envFiles) {
        const QString key = readDotEnvApiKey(path);
        if (!key.isEmpty())
            return key;
    }
    return {};
}

QString safeNexusPage(const QString& rawUrl) {
    const QUrl url(rawUrl);
    const QString host = url.host().toLower();
    if (url.scheme() != QStringLiteral("https") ||
        (host != QStringLiteral("www.nexusmods.com") && host != QStringLiteral("nexusmods.com")) ||
        !url.path().startsWith(QStringLiteral("/reddeadredemption2/mods/")))
        return {};
    return url.toString(QUrl::FullyEncoded);
}

QString safeImageUrl(const QString& rawUrl) {
    const QUrl url(rawUrl);
    if (url.scheme() != QStringLiteral("https") || url.host().isEmpty() ||
        !url.userInfo().isEmpty())
        return {};
    return url.toString(QUrl::FullyEncoded);
}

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

QString plainDescription(const QString& rawDescription) {
    QString description = rawDescription;
    description.replace(QRegularExpression(QStringLiteral(R"(\[url(?:=[^\]]*)?\](.*?)\[/url\])"),
                                           QRegularExpression::CaseInsensitiveOption |
                                               QRegularExpression::DotMatchesEverythingOption),
                        QStringLiteral("\\1"));
    description.replace(QRegularExpression(QStringLiteral(R"(\[br\]|\[/p\]|\[/h[1-6]\])"),
                                           QRegularExpression::CaseInsensitiveOption),
                        QStringLiteral("\n"));
    description.replace(QRegularExpression(QStringLiteral(R"(\[\*\])")), QStringLiteral("• "));
    description.remove(QRegularExpression(QStringLiteral(R"(\[[^\]]+\])")));
    QTextDocument document;
    document.setHtml(description);
    return document.toPlainText().trimmed();
}

QString displayError(int statusCode, const QString& networkMessage, bool apiKeyWasSent = false) {
    if (statusCode == 429)
        return QStringLiteral("Nexus Mods is rate limiting requests. Wait a moment, then retry.");
    if (statusCode == 401)
        return apiKeyWasSent
                   ? QStringLiteral(
                         "Nexus rejected NEXUS_MODS_API_KEY. Check the key and restart Satchel.")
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

NexusModsController::NexusModsController(QObject* parent)
    : QObject(parent), m_apiKey(nexusApiKey()) {}

QVariantList NexusModsController::mods() const { return m_mods; }
bool NexusModsController::loading() const { return m_loading; }
bool NexusModsController::hasMore() const { return !m_nextCursor.isEmpty() && !m_showingTrending; }
QString NexusModsController::error() const { return m_error; }
bool NexusModsController::showingTrending() const { return m_showingTrending; }
int NexusModsController::totalCount() const { return m_totalCount; }
bool NexusModsController::detailActive() const { return m_detailActive; }
bool NexusModsController::detailLoading() const { return m_detailLoading; }
bool NexusModsController::filesLoading() const { return m_filesLoading; }
bool NexusModsController::fileApiKeyAvailable() const { return !m_apiKey.isEmpty(); }
QString NexusModsController::detailError() const { return m_detailError; }
QString NexusModsController::filesError() const { return m_filesError; }
QVariantMap NexusModsController::detail() const { return m_detail; }
QVariantList NexusModsController::fileGroups() const { return m_fileGroups; }
bool NexusModsController::downloadActive() const { return m_downloadActive; }
double NexusModsController::downloadProgress() const {
    if (m_downloadTotal <= 0)
        return 0.0;
    return qBound(
        0.0, static_cast<double>(m_downloadReceived) / static_cast<double>(m_downloadTotal), 1.0);
}
QString NexusModsController::downloadError() const { return m_downloadError; }
QVariantMap NexusModsController::downloadMetadata() const { return m_downloadMetadata; }

void NexusModsController::loadTrending() {
    if (m_loading && m_reply)
        m_reply->abort();
    ++m_requestId;
    m_query.clear();
    m_nextCursor.clear();
    m_totalCount = 0;
    m_showingTrending = true;
    m_error.clear();
    m_mods.clear();
    m_loading = true;
    emit modsChanged();
    emit stateChanged();
    sendTrendingRequest();
}

void NexusModsController::loadBrowse(const QString& sortField) {
    static const QStringList supportedSorts{QStringLiteral("new"), QStringLiteral("updated"),
                                            QStringLiteral("endorsements")};
    if (!supportedSorts.contains(sortField))
        return;
    if (m_loading && m_reply)
        m_reply->abort();
    ++m_requestId;
    m_query.clear();
    m_sortField = sortField;
    m_nextCursor.clear();
    m_totalCount = 0;
    m_showingTrending = false;
    m_error.clear();
    m_mods.clear();
    m_loading = true;
    emit modsChanged();
    emit stateChanged();
    sendSearchRequest(false);
}

void NexusModsController::search(const QString& query, const QVariant& sortField) {
    const QString cleanQuery = query.trimmed();
    if (cleanQuery.isEmpty()) {
        loadTrending();
        return;
    }
    if (cleanQuery.size() < 2 || cleanQuery.size() > 100) {
        if (m_loading && m_reply)
            m_reply->abort();
        ++m_requestId;
        m_loading = false;
        m_showingTrending = false;
        m_query = cleanQuery;
        m_mods.clear();
        m_nextCursor.clear();
        m_totalCount = 0;
        m_error = cleanQuery.size() > 100
                      ? QStringLiteral("Search is limited to 100 characters.")
                      : QStringLiteral("Enter at least 2 characters to search Nexus Mods.");
        emit modsChanged();
        emit stateChanged();
        return;
    }
    if (m_loading && m_reply)
        m_reply->abort();
    ++m_requestId;
    m_query = cleanQuery;
    m_sortField = sortField.toString();
    m_nextCursor.clear();
    m_totalCount = 0;
    m_showingTrending = false;
    m_error.clear();
    m_mods.clear();
    m_loading = true;
    emit modsChanged();
    emit stateChanged();
    sendSearchRequest(false);
}

void NexusModsController::loadMore() {
    if (!m_loading && hasMore()) {
        m_loading = true;
        m_error.clear();
        emit stateChanged();
        sendSearchRequest(true);
    }
}

bool NexusModsController::openModPage(int index) const {
    if (index < 0 || index >= m_mods.size())
        return false;
    const QString url = safeNexusPage(m_mods.at(index).toMap().value("pageUrl").toString());
    return !url.isEmpty() && QDesktopServices::openUrl(QUrl(url));
}

bool NexusModsController::openSelectedModPage() const {
    const QString url = safeNexusPage(m_selectedPageUrl);
    return !url.isEmpty() && QDesktopServices::openUrl(QUrl(url));
}

bool NexusModsController::openSelectedModFilesPage() const {
    const QString safeUrl = safeNexusPage(m_selectedPageUrl);
    if (safeUrl.isEmpty())
        return false;
    QUrl url(safeUrl);
    QUrlQuery query(url);
    query.addQueryItem(QStringLiteral("tab"), QStringLiteral("files"));
    url.setQuery(query);
    return QDesktopServices::openUrl(url);
}

void NexusModsController::downloadFileVersion(const QVariantMap& version) {
    if (m_downloadActive)
        return;
    if (m_apiKey.isEmpty()) {
        setDownloadError(QStringLiteral(
            "Set NEXUS_MODS_API_KEY in the app environment or project .env before downloading."));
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
    m_downloadMetadata = {{"modId", m_detailGameScopedId},
                          {"fileId", fileId},
                          {"versionId", versionId},
                          {"version", version.value("version")},
                          {"fileName", fileName},
                          {"fileGroupName", version.value("fileGroupName")},
                          {"uploadedAt", version.value("uploadedAt")},
                          {"isUpdate", version.value("isUpdate").toBool()},
                          {"updateModName", version.value("updateModName")},
                          {"updateTarget", version.value("updateTarget")},
                          {"sourceUrl", m_selectedPageUrl}};
    m_downloadActive = true;
    emit downloadStateChanged();
    requestDownloadLink();
}

bool NexusModsController::handleNxmUrl(const QString& rawUrl) {
    if (!m_downloadActive || !m_waitingForNxm) {
        emit nxmLinkHandled(
            QStringLiteral("No Nexus download is waiting for this link. Start Install in "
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
    if (receivedModId != m_detailGameScopedId)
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
                     receivedFileId, m_detailGameScopedId, expectedFileId);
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
    if (m_downloadFile) {
        m_downloadFile->cancelWriting();
        m_downloadFile.reset();
    }
    m_downloadActive = false;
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
            QUrl page(m_selectedPageUrl);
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
    m_downloadActive = false;
    m_downloadError.clear();
    m_downloadPath.clear();
    m_downloadWriteError.clear();
    emit downloadStateChanged();
    emit packageReady(stagedPath, metadata);
}

void NexusModsController::setDownloadError(const QString& message) {
    if (m_downloadFile) {
        m_downloadFile->cancelWriting();
        m_downloadFile.reset();
    }
    m_downloadActive = false;
    m_waitingForNxm = false;
    m_downloadError = message;
    m_downloadPath.clear();
    emit downloadStateChanged();
}

void NexusModsController::showModDetails(int index) {
    if (index < 0 || index >= m_mods.size())
        return;

    if (m_downloadActive)
        cancelDownload();
    ++m_detailRequestId;
    cancelDetailRequests();
    const QVariantMap listing = m_mods.at(index).toMap();
    m_detailGameScopedId = listing.value("gameScopedId").toString();
    m_selectedPageUrl = safeNexusPage(listing.value("pageUrl").toString());
    m_updateCheckFileId.clear();
    m_detail = listing;
    m_detail.insert("description", QString{});
    m_detail.insert("primaryImageUrl", listing.value("thumbnailUrl"));
    m_detail.insert("galleryImages", QVariantList{});
    m_detail.insert("tags", QVariantList{});
    m_detail.insert("views", QVariant{});
    m_detail.insert("uniqueDownloads", QVariant{});
    m_detail.insert("adultContent", false);
    m_fileGroups.clear();
    m_detailError.clear();
    m_filesError.clear();
    m_downloadError.clear();
    m_downloadMetadata.clear();
    emit downloadStateChanged();
    m_detailActive = true;
    m_detailLoading = true;
    m_filesLoading = false;
    m_expandFileGroupsForUpdateCheck = false;
    emit detailStateChanged();

    static const QRegularExpression numericId(QStringLiteral("^[0-9]+$"));
    if (!numericId.match(m_detailGameScopedId).hasMatch()) {
        setDetailError(QStringLiteral("Nexus did not provide a mod ID for this listing."));
        return;
    }
    sendDetailRequests();
}

bool NexusModsController::showModDetailsById(const QString& gameScopedId, const QString& fileId) {
    static const QRegularExpression numericId(QStringLiteral("^[0-9]+$"));
    if (!numericId.match(gameScopedId).hasMatch())
        return false;
    if (m_downloadActive)
        cancelDownload();
    ++m_detailRequestId;
    cancelDetailRequests();
    m_detailGameScopedId = gameScopedId;
    m_updateCheckFileId = fileId;
    m_selectedPageUrl = QStringLiteral("https://www.nexusmods.com/%1/mods/%2")
                            .arg(QLatin1String(kGameDomain), gameScopedId);
    m_detail = {{"gameScopedId", gameScopedId}, {"pageUrl", m_selectedPageUrl}};
    m_fileGroups.clear();
    m_detailError.clear();
    m_filesError.clear();
    m_downloadError.clear();
    m_downloadMetadata.clear();
    emit downloadStateChanged();
    m_detailActive = true;
    m_detailLoading = true;
    m_filesLoading = false;
    m_expandFileGroupsForUpdateCheck = true;
    emit detailStateChanged();
    sendDetailRequests();
    return true;
}

void NexusModsController::closeModDetails() {
    if (m_downloadActive)
        cancelDownload();
    m_detailActive = false;
    emit detailStateChanged();
}

void NexusModsController::retryModDetails() {
    static const QRegularExpression numericId(QStringLiteral("^[0-9]+$"));
    if (!m_detailActive || !numericId.match(m_detailGameScopedId).hasMatch())
        return;
    ++m_detailRequestId;
    cancelDetailRequests();
    m_detailError.clear();
    m_filesError.clear();
    m_detailLoading = true;
    m_filesLoading = false;
    emit detailStateChanged();
    sendDetailRequests();
}

void NexusModsController::toggleFileVersions(int index) {
    if (index < 0 || index >= m_fileGroups.size())
        return;
    QVariantMap group = m_fileGroups.at(index).toMap();
    const bool expanded = group.value("expanded").toBool();
    if (expanded && group.value("versionsError").toString().isEmpty()) {
        group.insert("expanded", false);
        m_fileGroups[index] = group;
        emit detailStateChanged();
        return;
    }

    group.insert("expanded", true);
    m_fileGroups[index] = group;
    if (!group.value("versionsLoaded").toBool() && !group.value("versionsLoading").toBool()) {
        if (m_apiKey.isEmpty()) {
            group.insert(
                "versionsError",
                QStringLiteral("File versions require NEXUS_MODS_API_KEY in the app environment "
                               "or project .env."));
            m_fileGroups[index] = group;
            emit detailStateChanged();
            return;
        }
        const QString fileId = group.value("id").toString();
        if (fileId.isEmpty()) {
            group.insert("versionsError", QStringLiteral("Nexus did not provide a file ID."));
            m_fileGroups[index] = group;
        } else {
            group.insert("versionsLoading", true);
            group.insert("versionsError", QString{});
            m_fileGroups[index] = group;
            sendFileVersionsRequest(fileId, m_detailRequestId);
        }
    }
    emit detailStateChanged();
}

void NexusModsController::showVisualReviewSample() {
    m_mods = {
        QVariantMap{
            {"name", "Sample: Frontier Horses"},
            {"summary", "A visual-review example showing a longer mod summary in the catalog row."},
            {"author", "Sample author"},
            {"version", QString{}},
            {"category", QString{}},
            {"downloads", QVariant{}},
            {"endorsements", QVariant{}},
            {"thumbnailUrl", QString{}},
            {"pageUrl", "https://www.nexusmods.com/reddeadredemption2/mods/1"},
            {"trending", true}},
        QVariantMap{{"name", "Sample: Campfire Smoke Rework"},
                    {"summary", "Sample content for the Discovery visual review."},
                    {"author", "Another sample author"},
                    {"version", QString{}},
                    {"category", QString{}},
                    {"downloads", QVariant{}},
                    {"endorsements", QVariant{}},
                    {"thumbnailUrl", QString{}},
                    {"pageUrl", "https://www.nexusmods.com/reddeadredemption2/mods/2"},
                    {"trending", true}},
        QVariantMap{{"name", "Sample: Improved Wagons"},
                    {"summary", "Fictional listing used only in the app's visual-review capture."},
                    {"author", "Sample contributor"},
                    {"version", QString{}},
                    {"category", QString{}},
                    {"downloads", QVariant{}},
                    {"endorsements", QVariant{}},
                    {"thumbnailUrl", QString{}},
                    {"pageUrl", "https://www.nexusmods.com/reddeadredemption2/mods/3"},
                    {"trending", true}},
        QVariantMap{{"name", "Sample: Trail Lanterns"},
                    {"summary", "Fictional listing shown only in this visual-review capture."},
                    {"author", "Sample contributor"},
                    {"version", QString{}},
                    {"category", QString{}},
                    {"downloads", QVariant{}},
                    {"endorsements", QVariant{}},
                    {"thumbnailUrl", QString{}},
                    {"pageUrl", "https://www.nexusmods.com/reddeadredemption2/mods/4"},
                    {"trending", true}},
        QVariantMap{{"name", "Sample: Camp Supplies"},
                    {"summary", "Fictional sample row for the top-five trending feed."},
                    {"author", "Sample author"},
                    {"version", QString{}},
                    {"category", QString{}},
                    {"downloads", QVariant{}},
                    {"endorsements", QVariant{}},
                    {"thumbnailUrl", QString{}},
                    {"pageUrl", "https://www.nexusmods.com/reddeadredemption2/mods/5"},
                    {"trending", true}}};
    m_loading = false;
    m_showingTrending = true;
    m_error.clear();
    m_nextCursor.clear();
    m_totalCount = static_cast<int>(m_mods.size());
    ++m_requestId;
    if (m_reply)
        m_reply->abort();
    emit modsChanged();
    emit stateChanged();
}

void NexusModsController::showVisualReviewSearchSample() {
    m_mods = {
        QVariantMap{
            {"name", "Sample: Horse Coat Variations"},
            {"summary",
             "Search-result example with a longer summary to show the catalog's text wrapping."},
            {"author", "Sample author"},
            {"version", "1.4"},
            {"category", "Visuals and Graphics"},
            {"downloads", 12840},
            {"endorsements", 612},
            {"thumbnailUrl", QString{}},
            {"pageUrl", "https://www.nexusmods.com/reddeadredemption2/mods/11"},
            {"trending", false}},
        QVariantMap{{"name", "Sample: Horse Handling"},
                    {"summary", "A compact search-result summary."},
                    {"author", "Another sample author"},
                    {"version", "2.0"},
                    {"category", "Gameplay"},
                    {"downloads", 4830},
                    {"endorsements", 207},
                    {"thumbnailUrl", QString{}},
                    {"pageUrl", "https://www.nexusmods.com/reddeadredemption2/mods/12"},
                    {"trending", false}},
        QVariantMap{{"name", "Sample: Stable Improvements"},
                    {"summary", "Fictional listing used in the Discovery visual review."},
                    {"author", "Sample contributor"},
                    {"version", "1.1"},
                    {"category", "Immersion"},
                    {"downloads", 2190},
                    {"endorsements", 96},
                    {"thumbnailUrl", QString{}},
                    {"pageUrl", "https://www.nexusmods.com/reddeadredemption2/mods/13"},
                    {"trending", false}}};
    m_loading = false;
    m_showingTrending = false;
    m_error.clear();
    m_nextCursor = QStringLiteral("visual-review-next-page");
    m_totalCount = 128;
    ++m_requestId;
    if (m_reply)
        m_reply->abort();
    emit modsChanged();
    emit stateChanged();
}

void NexusModsController::showVisualReviewErrorSample() {
    m_mods.clear();
    m_loading = false;
    m_showingTrending = false;
    m_error = QStringLiteral("Nexus Mods is temporarily unavailable. Try again later.");
    m_nextCursor.clear();
    m_totalCount = 0;
    ++m_requestId;
    if (m_reply)
        m_reply->abort();
    emit modsChanged();
    emit stateChanged();
}

void NexusModsController::showVisualReviewDetailSample() {
    ++m_detailRequestId;
    cancelDetailRequests();
    m_detailActive = true;
    m_detailLoading = false;
    m_filesLoading = false;
    m_detailError.clear();
    m_filesError.clear();
    m_detailGameScopedId = QStringLiteral("1");
    m_selectedPageUrl = QStringLiteral("https://www.nexusmods.com/reddeadredemption2/mods/1");
    m_detail = {{"id", "sample-mod-id"},
                {"gameScopedId", "1"},
                {"name", "Sample: Frontier Horses"},
                {"summary", "A fictional RDR 2 horse appearance and handling mod."},
                {"description",
                 plainDescription(QStringLiteral(
                     "Sample: A longer mod description for visual review.<br /><br />"
                     "This fictional listing demonstrates how Nexus details read in Satchel.<br />"
                     "Requirements: a fictional visual-review entry."))},
                {"author", "Sample author"},
                {"uploader", "Sample uploader"},
                {"category", "Gameplay"},
                {"version", "1.4"},
                {"downloads", 12840},
                {"uniqueDownloads", 10210},
                {"endorsements", 612},
                {"views", 38120},
                {"tags", QVariantList{QStringLiteral("Horses"), QStringLiteral("Gameplay")}},
                {"primaryImageUrl", QString{}},
                {"galleryImages", QVariantList{}},
                {"adultContent", false},
                {"isSample", true},
                {"pageUrl", m_selectedPageUrl}};
    m_fileGroups = {
        QVariantMap{{"id", "sample-file-1"},
                    {"name", "Main file"},
                    {"isActive", true},
                    {"lastUploadedAt", "2026-11-18T09:30:00Z"},
                    {"versionsCount", 2},
                    {"archivedCount", 0},
                    {"removedCount", 0},
                    {"expanded", true},
                    {"versionsLoaded", true},
                    {"versionsLoading", false},
                    {"versionsError", QString{}},
                    {"versions", QVariantList{QVariantMap{{"name", "Frontier Horses"},
                                                          {"version", "1.4"},
                                                          {"category", "main"},
                                                          {"uploadedAt", "2026-11-18T09:30:00Z"},
                                                          {"sizeBytes", 24800000},
                                                          {"securityScanStatus", "cleared"},
                                                          {"isPrimary", true},
                                                          {"supportsModManagers", true}},
                                              QVariantMap{{"name", "Frontier Horses"},
                                                          {"version", "1.3"},
                                                          {"category", "old_version"},
                                                          {"uploadedAt", "2026-08-04T11:00:00Z"},
                                                          {"sizeBytes", 23100000},
                                                          {"securityScanStatus", "cleared"},
                                                          {"isPrimary", false},
                                                          {"supportsModManagers", true}}}}},
        QVariantMap{{"id", "sample-file-2"},
                    {"name", "Optional reins textures"},
                    {"isActive", true},
                    {"lastUploadedAt", "2026-10-02T14:00:00Z"},
                    {"versionsCount", 1},
                    {"archivedCount", 0},
                    {"removedCount", 0},
                    {"expanded", false},
                    {"versionsLoaded", false},
                    {"versionsLoading", false},
                    {"versionsError", QString{}},
                    {"versions", QVariantList{}}}};
    emit detailStateChanged();
}

void NexusModsController::sendDetailRequests() {
    const QString path =
        QStringLiteral("/games/%1/mods/%2").arg(QLatin1String(kGameDomain), m_detailGameScopedId);
    QNetworkReply* reply = m_network.get(apiRequest(path));
    m_modDetailReply = reply;
    const int detailRequestId = m_detailRequestId;
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, detailRequestId] { finishModDetailRequest(reply, detailRequestId); });
}

void NexusModsController::finishModDetailRequest(QNetworkReply* reply, int detailRequestId) {
    const QByteArray payload = reply->readAll();
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const auto networkError = reply->error();
    const QString networkMessage = reply->errorString();
    reply->deleteLater();
    if (detailRequestId != m_detailRequestId)
        return;
    m_modDetailReply = nullptr;
    m_detailLoading = false;
    if (networkError != QNetworkReply::NoError || statusCode >= 400) {
        m_expandFileGroupsForUpdateCheck = false;
        m_updateCheckFileId.clear();
        setDetailError(displayError(statusCode, networkMessage));
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    const QJsonObject root = document.object();
    const QJsonObject data = root.value("data").toObject();
    if (parseError.error != QJsonParseError::NoError || !document.isObject() ||
        data.value("game_scoped_id").toString().isEmpty()) {
        setDetailError(QStringLiteral("Nexus Mods returned incomplete mod details. Try again."));
        return;
    }

    m_detail = parseModDetail(data);
    m_selectedPageUrl = m_detail.value("pageUrl").toString();
    m_filesLoading = true;
    emit detailStateChanged();

    if (m_apiKey.isEmpty()) {
        m_expandFileGroupsForUpdateCheck = false;
        m_filesLoading = false;
        m_filesError =
            QStringLiteral("Nexus requires NEXUS_MODS_API_KEY in the app environment or project "
                           ".env to load file and version details. Public browsing and mod "
                           "descriptions remain available.");
        emit detailStateChanged();
        return;
    }

    const QString modId = data.value("id").toString();
    if (modId.isEmpty()) {
        m_filesLoading = false;
        m_filesError = QStringLiteral("Nexus did not provide a file-list ID.");
        emit detailStateChanged();
        return;
    }
    QNetworkReply* fileReply =
        m_network.get(apiRequest(QStringLiteral("/mods/%1/files").arg(modId), m_apiKey.toUtf8()));
    m_fileGroupsReply = fileReply;
    connect(fileReply, &QNetworkReply::finished, this, [this, fileReply, detailRequestId] {
        finishFileGroupsRequest(fileReply, detailRequestId);
    });
}

void NexusModsController::finishFileGroupsRequest(QNetworkReply* reply, int detailRequestId) {
    const QByteArray payload = reply->readAll();
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const auto networkError = reply->error();
    const QString networkMessage = reply->errorString();
    reply->deleteLater();
    if (detailRequestId != m_detailRequestId)
        return;
    m_fileGroupsReply = nullptr;
    m_filesLoading = false;
    if (networkError != QNetworkReply::NoError || statusCode >= 400) {
        m_expandFileGroupsForUpdateCheck = false;
        m_filesError = displayError(statusCode, networkMessage, true);
        emit detailStateChanged();
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    const QJsonObject data = document.object().value("data").toObject();
    const QJsonValue fileGroupsValue = data.value("mod_files");
    if (parseError.error != QJsonParseError::NoError || !document.isObject() ||
        !fileGroupsValue.isArray()) {
        m_expandFileGroupsForUpdateCheck = false;
        m_filesError = QStringLiteral("Nexus Mods returned an unreadable file list.");
        m_fileGroups.clear();
        emit detailStateChanged();
        return;
    }
    const QJsonArray items = fileGroupsValue.toArray();
    if (items.isEmpty()) {
        m_expandFileGroupsForUpdateCheck = false;
        m_filesError.clear();
        m_fileGroups.clear();
        emit detailStateChanged();
        return;
    }

    m_fileGroups.clear();
    for (const auto& value : items) {
        if (value.isObject())
            m_fileGroups.append(parseFileGroup(value.toObject()));
    }
    emit detailStateChanged();
    if (m_expandFileGroupsForUpdateCheck) {
        m_expandFileGroupsForUpdateCheck = false;
        for (qsizetype index = 0; index < m_fileGroups.size(); ++index) {
            const QVariantMap group = m_fileGroups.at(index).toMap();
            if (group.value("isActive").toBool() &&
                group.value("id").toString() == m_updateCheckFileId)
                toggleFileVersions(static_cast<int>(index));
        }
        m_updateCheckFileId.clear();
    }
}

void NexusModsController::sendFileVersionsRequest(const QString& fileId, int detailRequestId) {
    if (m_fileVersionReplies.contains(fileId))
        return;
    QNetworkReply* reply = m_network.get(
        apiRequest(QStringLiteral("/mod-files/%1/versions").arg(fileId), m_apiKey.toUtf8()));
    m_fileVersionReplies.insert(fileId, reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, fileId, detailRequestId] {
        finishFileVersionsRequest(reply, fileId, detailRequestId);
    });
}

void NexusModsController::finishFileVersionsRequest(QNetworkReply* reply, const QString& fileId,
                                                    int detailRequestId) {
    const QByteArray payload = reply->readAll();
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const auto networkError = reply->error();
    const QString networkMessage = reply->errorString();
    reply->deleteLater();
    if (m_fileVersionReplies.value(fileId).data() == reply)
        m_fileVersionReplies.remove(fileId);
    if (detailRequestId != m_detailRequestId)
        return;

    int groupIndex = -1;
    for (qsizetype index = 0; index < m_fileGroups.size(); ++index) {
        if (m_fileGroups.at(index).toMap().value("id").toString() == fileId) {
            groupIndex = static_cast<int>(index);
            break;
        }
    }
    if (groupIndex < 0)
        return;

    QVariantMap group = m_fileGroups.at(groupIndex).toMap();
    group.insert("versionsLoading", false);
    if (networkError != QNetworkReply::NoError || statusCode >= 400) {
        group.insert("versionsError", displayError(statusCode, networkMessage, true));
    } else {
        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
        const QJsonValue versionsValue =
            document.object().value("data").toObject().value("versions");
        if (parseError.error != QJsonParseError::NoError || !document.isObject() ||
            !versionsValue.isArray()) {
            group.insert("versionsError",
                         QStringLiteral("Nexus Mods returned unreadable version details."));
        } else {
            QVariantList versions;
            const QJsonArray items = versionsValue.toArray();
            for (const auto& value : items) {
                if (value.isObject())
                    versions.append(parseFileVersion(value.toObject()));
            }
            group.insert("versions", versions);
            group.insert("versionsLoaded", true);
            group.insert("versionsError", QString{});
        }
    }
    m_fileGroups[groupIndex] = group;
    emit detailStateChanged();
}

void NexusModsController::cancelDetailRequests() {
    const auto abortReply = [](QPointer<QNetworkReply>& reply) {
        if (reply) {
            reply->abort();
            reply->deleteLater();
            reply = nullptr;
        }
    };
    abortReply(m_modDetailReply);
    abortReply(m_fileGroupsReply);
    for (const auto& reply : m_fileVersionReplies) {
        if (reply) {
            reply->abort();
            reply->deleteLater();
        }
    }
    m_fileVersionReplies.clear();
}

QVariantMap NexusModsController::parseModDetail(const QJsonObject& item) const {
    const QJsonObject stats = item.value("stats").toObject();
    const QJsonObject primaryImage = item.value("primary_image").toObject();
    const bool adultContent = item.value("adult_content").toBool();
    const QString primaryImageUrl = safeImageUrl(
        primaryImage.value(adultContent ? "blurred_large_thumbnail_url" : "large_thumbnail_url")
            .toString());
    QVariantList galleryImages;
    const QJsonArray images = item.value("gallery_images").toArray();
    for (const auto& imageValue : images) {
        if (!imageValue.isObject())
            continue;
        const QJsonObject image = imageValue.toObject();
        const QString imageUrl = safeImageUrl(
            image.value(adultContent ? "blurred_large_thumbnail_url" : "large_thumbnail_url")
                .toString());
        if (!imageUrl.isEmpty())
            galleryImages.append(QVariantMap{
                {"title", image.value("title").toString()},
                {"url", imageUrl},
                {"thumbnailUrl",
                 safeImageUrl(image.value(adultContent ? "blurred_thumbnail_url" : "thumbnail_url")
                                  .toString())}});
    }
    QVariantList tags;
    for (const auto& tag : item.value("tags").toArray()) {
        if (tag.isObject()) {
            const QString name = tag.toObject().value("name").toString();
            if (!name.isEmpty())
                tags.append(name);
        }
    }
    const QJsonObject mainFileVersion = item.value("main_file_version").toObject();
    const QString gameScopedId = item.value("game_scoped_id").toString();
    return {{"id", item.value("id").toString()},
            {"gameScopedId", gameScopedId},
            {"name", item.value("name").toString()},
            {"summary", m_detail.value("summary")},
            {"description", plainDescription(item.value("description").toString())},
            {"author", item.value("author").toString()},
            {"uploader", item.value("uploader").toObject().value("name").toString()},
            {"category", categoryName(item.value("category"))},
            {"version", item.value("version").toString()},
            {"downloads", stats.value("downloads").toVariant()},
            {"uniqueDownloads", stats.value("unique_downloads").toVariant()},
            {"endorsements", stats.value("endorsements").toVariant()},
            {"views", stats.value("views").toVariant()},
            {"tags", tags},
            {"primaryImageUrl", primaryImageUrl},
            {"galleryImages", galleryImages},
            {"adultContent", adultContent},
            {"mainFileVersionCount", mainFileVersion.value("count").toInt()},
            {"pageUrl", QStringLiteral("https://www.nexusmods.com/%1/mods/%2")
                            .arg(QLatin1String(kGameDomain), gameScopedId)}};
}

QVariantMap NexusModsController::parseFileGroup(const QJsonObject& item) const {
    return {{"id", item.value("id").toString()},
            {"name", item.value("name").toString()},
            {"isActive", item.value("is_active").toBool()},
            {"lastUploadedAt", item.value("last_file_uploaded_at").toString()},
            {"versionsCount", item.value("versions_count").toInt()},
            {"archivedCount", item.value("archived_count").toInt()},
            {"removedCount", item.value("removed_count").toInt()},
            {"expanded", false},
            {"versionsLoaded", false},
            {"versionsLoading", false},
            {"versionsError", QString{}},
            {"versions", QVariantList{}}};
}

QVariantMap NexusModsController::parseFileVersion(const QJsonObject& item) const {
    const QJsonObject file = item.value("file").toObject();
    const QJsonObject stats = item.value("stats").toObject();
    return {{"id", item.value("id").toString()},
            {"gameScopedId", item.value("game_scoped_id").toString()},
            {"fileId", file.value("id").toString()},
            {"name", item.value("name").toString()},
            {"fileName", file.value("name").toString()},
            {"version", item.value("version").toString()},
            {"category", item.value("category").toString()},
            {"uploadedAt", item.value("uploaded_at").toString()},
            {"sizeBytes", item.value("size_in_bytes").toVariant()},
            {"downloads", stats.value("downloads").toVariant()},
            {"securityScanStatus", item.value("security_scan_status").toString()},
            {"supportsModManagers", item.value("supports_mod_managers").toBool()},
            {"isPrimary", item.value("is_primary").toBool()}};
}

void NexusModsController::setDetailError(const QString& message) {
    m_detailError = message;
    m_detailLoading = false;
    m_filesLoading = false;
    emit detailStateChanged();
}

void NexusModsController::sendTrendingRequest() {
    QNetworkReply* reply =
        m_network.get(apiRequest(QStringLiteral("/games/%1/trending-mods").arg(kGameDomain)));
    m_reply = reply;
    const int requestId = m_requestId;
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, requestId] { finishRequest(reply, requestId, false, true); });
}

void NexusModsController::sendSearchRequest(bool append) {
    QJsonObject filters{{"games", QJsonArray{QString::fromLatin1(kGameDomain)}}};
    QJsonObject pagination{{"type", "cursor"}, {"page_size", 20}};
    if (append)
        pagination.insert("cursor", m_nextCursor);
    QJsonObject body{{"filters", filters},
                     {"sort", QJsonObject{{"field", m_sortField}, {"direction", "desc"}}},
                     {"pagination", pagination}};
    if (!m_query.isEmpty())
        body.insert("query", m_query);
    QNetworkRequest request = apiRequest(QStringLiteral("/mods/search"));
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Satchel/%1 (RDR2 mod manager)")
                          .arg(QCoreApplication::applicationVersion()));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    QNetworkReply* reply =
        m_network.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    m_reply = reply;
    const int requestId = m_requestId;
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, requestId, append] { finishRequest(reply, requestId, append, false); });
}

void NexusModsController::finishRequest(QNetworkReply* reply, int requestId, bool append,
                                        bool trending) {
    const QByteArray payload = reply->readAll();
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const auto networkError = reply->error();
    const QString networkMessage = reply->errorString();
    reply->deleteLater();
    if (requestId != m_requestId)
        return;
    m_reply = nullptr;
    m_loading = false;
    if (networkError != QNetworkReply::NoError || statusCode >= 400) {
        setError(displayError(statusCode, networkMessage));
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        setError(QStringLiteral("Nexus Mods returned an unreadable response. Try again."));
        return;
    }
    const QJsonObject root = document.object();
    const QJsonObject data = root.value("data").toObject();
    const QJsonArray items = data.value("mods").toArray();
    QVariantList nextMods = append ? m_mods : QVariantList{};
    for (const auto& value : items) {
        if (!value.isObject())
            continue;
        const QJsonObject item = value.toObject();
        nextMods.append(trending ? trendingMod(item) : searchMod(item));
    }
    m_mods = nextMods;
    if (trending) {
        m_nextCursor.clear();
        m_totalCount = static_cast<int>(m_mods.size());
    } else {
        const QJsonObject meta = root.value("meta").toObject();
        const QJsonValue cursor = meta.value("next_cursor");
        m_nextCursor = cursor.isNull() || cursor.isUndefined() ? QString{} : cursor.toString();
        m_totalCount = meta.value("total_count").toInt();
    }
    m_error.clear();
    emit modsChanged();
    emit stateChanged();
}

void NexusModsController::setError(const QString& message) {
    m_error = message;
    m_loading = false;
    emit stateChanged();
}

QVariantMap NexusModsController::searchMod(const QJsonObject& item) const {
    const QString gameScopedId = item.value("game_scoped_id").toString();
    return {{"modId", item.value("id").toString()},
            {"gameScopedId", gameScopedId},
            {"name", item.value("name").toString()},
            {"summary", item.value("summary").toString()},
            {"author", authorName(item.value("author"))},
            {"version", item.value("version").toString()},
            {"category", categoryName(item.value("category"))},
            {"downloads", item.value("downloads").toVariant()},
            {"endorsements", item.value("endorsements").toVariant()},
            {"thumbnailUrl", item.value("thumbnail_url").toString()},
            {"pageUrl", QStringLiteral("https://www.nexusmods.com/%1/mods/%2")
                            .arg(QLatin1String(kGameDomain), gameScopedId)},
            {"trending", false}};
}

QVariantMap NexusModsController::trendingMod(const QJsonObject& item) const {
    const QString pageUrl = safeNexusPage(item.value("mod_page_url").toString());
    static const QRegularExpression modIdPattern(
        QStringLiteral("^/reddeadredemption2/mods/([0-9]+)(?:/|$)"));
    const QUrl url(pageUrl);
    const auto match = modIdPattern.match(url.path());
    const QString gameScopedId = match.hasMatch() ? match.captured(1) : QString{};
    return {{"modId", QString{}},
            {"gameScopedId", gameScopedId},
            {"name", item.value("name").toString()},
            {"summary", item.value("summary").toString()},
            {"author", item.value("author").toString()},
            {"version", QString{}},
            {"category", QString{}},
            {"downloads", QVariant{}},
            {"endorsements", QVariant{}},
            {"thumbnailUrl", item.value("picture_url").toString()},
            {"pageUrl", pageUrl},
            {"trending", true}};
}
