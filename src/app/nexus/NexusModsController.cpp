#include "NexusModsController.h"

#include "../game/AppSettings.h"
#include "../storage/AppDatabase.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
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

QString nexusModIdFromUrl(const QString& rawUrl) {
    const QUrl url(rawUrl.trimmed());
    const QString host = url.host().toLower();
    if (url.scheme() != QStringLiteral("https") ||
        (host != QStringLiteral("www.nexusmods.com") && host != QStringLiteral("nexusmods.com")))
        return {};
    const QStringList parts = url.path().split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (parts.size() < 3 ||
        parts.at(0).compare(QStringLiteral("reddeadredemption2"), Qt::CaseInsensitive) != 0 ||
        parts.at(1).compare(QStringLiteral("mods"), Qt::CaseInsensitive) != 0)
        return {};
    bool numeric = false;
    parts.at(2).toLongLong(&numeric);
    return numeric ? parts.at(2) : QString{};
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

} // namespace

NexusModsController::NexusModsController(QString settingsFilePath, AppDatabase& database,
                                         SecretStore* secretStore, QObject* parent)
    : QObject(parent), m_settingsFilePath(std::move(settingsFilePath)), m_secretStore(secretStore),
      m_libraryStore(database) {
    QString keyError;
    m_apiKey = AppSettings(m_settingsFilePath, m_secretStore).nexusApiKey(&keyError);
    if (!keyError.isEmpty())
        m_apiKeyError = std::move(keyError);
    loadDownloadLibrary();
}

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
bool NexusModsController::apiKeyValidating() const { return m_apiKeyValidating; }
QString NexusModsController::apiKeyError() const { return m_apiKeyError; }

void NexusModsController::saveApiKey(const QString& key) {
    const QString candidate = key.trimmed();
    if (m_apiKeyValidating)
        return;
    if (candidate.isEmpty()) {
        m_apiKeyError = QStringLiteral("Enter your Nexus API key, then choose Save and check.");
        emit apiKeyStateChanged();
        return;
    }

    m_pendingApiKey = candidate;
    m_apiKeyValidating = true;
    m_apiKeyError.clear();
    emit apiKeyStateChanged();

    QNetworkRequest request(
        QUrl(QStringLiteral("https://api.nexusmods.com/v1/users/validate.json")));
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Satchel/%1 (RDR2 mod manager)")
                          .arg(QCoreApplication::applicationVersion()));
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("apikey", candidate.toUtf8());
    request.setTransferTimeout(20000);
    QNetworkReply* reply = m_network.get(request);
    m_apiKeyValidationReply = reply;
    connect(reply, &QNetworkReply::finished, this,
            [this, reply] { finishApiKeyValidation(reply); });
}

void NexusModsController::clearApiKey() {
    if (m_apiKeyValidationReply)
        m_apiKeyValidationReply->abort();
    m_apiKeyValidating = false;
    m_pendingApiKey.clear();
    QString error;
    if (!AppSettings(m_settingsFilePath, m_secretStore).clearNexusApiKey(&error)) {
        m_apiKeyError = std::move(error);
        emit apiKeyStateChanged();
        return;
    }
    m_apiKey.clear();
    m_apiKeyError.clear();
    emit apiKeyStateChanged();
}

void NexusModsController::finishApiKeyValidation(QNetworkReply* reply) {
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const auto networkError = reply->error();
    reply->deleteLater();
    m_apiKeyValidationReply = nullptr;
    m_apiKeyValidating = false;

    if (networkError == QNetworkReply::OperationCanceledError) {
        m_pendingApiKey.clear();
        emit apiKeyStateChanged();
        return;
    }
    if (networkError == QNetworkReply::NoError && statusCode >= 200 && statusCode < 300) {
        QString error;
        if (AppSettings(m_settingsFilePath, m_secretStore)
                .saveNexusApiKey(m_pendingApiKey, &error)) {
            m_apiKey = m_pendingApiKey;
            m_apiKeyError.clear();
        } else {
            m_apiKeyError = std::move(error);
        }
    } else if (statusCode == 401) {
        m_apiKeyError =
            QStringLiteral("Nexus rejected this key. Copy your Personal API Key from Nexus "
                           "and try again.");
    } else if (statusCode == 429) {
        m_apiKeyError =
            QStringLiteral("Nexus Mods is rate limiting requests. Wait a moment, then try again.");
    } else {
        m_apiKeyError = QStringLiteral("Satchel could not reach Nexus to check this key. Check "
                                       "your connection and try again.");
    }
    m_pendingApiKey.clear();
    emit apiKeyStateChanged();
}
QString NexusModsController::detailError() const { return m_detailError; }
QString NexusModsController::filesError() const { return m_filesError; }
QVariantMap NexusModsController::detail() const { return m_detail; }
QVariantList NexusModsController::fileGroups() const { return m_fileGroups; }
bool NexusModsController::downloadActive() const { return m_downloadActive; }
bool NexusModsController::waitingForNxm() const { return m_waitingForNxm; }
double NexusModsController::downloadProgress() const {
    if (m_downloadTotal <= 0)
        return 0.0;
    return qBound(
        0.0, static_cast<double>(m_downloadReceived) / static_cast<double>(m_downloadTotal), 1.0);
}
QString NexusModsController::downloadError() const { return m_downloadError; }
QVariantMap NexusModsController::downloadMetadata() const { return m_downloadMetadata; }
bool NexusModsController::nexusLinkLoading() const { return m_linkInfoLoading; }
QVariantMap NexusModsController::nexusLinkInfo() const { return m_linkInfo; }
QString NexusModsController::nexusLinkError() const { return m_linkInfoError; }
bool NexusModsController::readerLoading() const { return m_readerLoading; }
QString NexusModsController::readerError() const { return m_readerError; }
QVariantMap NexusModsController::readerDetail() const { return m_readerDetail; }
QString NexusModsController::readerModId() const { return m_readerModId; }

void NexusModsController::fetchNexusLinkInfo(const QString& url) {
    ++m_linkInfoRequestId;
    if (m_linkInfoReply) {
        m_linkInfoReply->abort();
        m_linkInfoReply->deleteLater();
        m_linkInfoReply = nullptr;
    }
    m_linkInfo.clear();
    m_linkInfoError.clear();
    m_linkInfoLoading = false;
    if (url.trimmed().isEmpty()) {
        emit nexusLinkChanged();
        return;
    }
    const QString modId = nexusModIdFromUrl(url);
    if (modId.isEmpty()) {
        m_linkInfoError = QStringLiteral("That doesn't look like an RDR2 Nexus mod page link.");
        emit nexusLinkChanged();
        return;
    }
    m_linkInfoLoading = true;
    emit nexusLinkChanged();
    const int requestId = m_linkInfoRequestId;
    QNetworkReply* reply = m_network.get(apiRequest(
        QStringLiteral("/games/%1/mods/%2").arg(QString::fromLatin1(kGameDomain), modId)));
    m_linkInfoReply = reply;
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, requestId, modId] { finishNexusLinkInfo(reply, requestId, modId); });
}

void NexusModsController::finishNexusLinkInfo(QNetworkReply* reply, int requestId,
                                              const QString& modId) {
    const QByteArray payload = reply->readAll();
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QString networkMessage = reply->errorString();
    const auto networkError = reply->error();
    reply->deleteLater();
    m_linkInfoReply = nullptr;
    if (requestId != m_linkInfoRequestId)
        return;
    m_linkInfoLoading = false;
    if (networkError != QNetworkReply::NoError || statusCode >= 400) {
        m_linkInfoError = displayError(statusCode, networkMessage, !m_apiKey.isEmpty());
        emit nexusLinkChanged();
        return;
    }
    const QJsonDocument document = QJsonDocument::fromJson(payload);
    const QJsonObject data = document.object().value("data").toObject();
    if (data.isEmpty()) {
        m_linkInfoError = QStringLiteral("Nexus did not provide details for that mod.");
        emit nexusLinkChanged();
        return;
    }
    const QVariantMap parsed = parseModDetail(data);
    m_linkInfo = {{"modId", parsed.value("gameScopedId").toString().isEmpty()
                                ? modId
                                : parsed.value("gameScopedId")},
                  {"name", parsed.value("name")},
                  {"version", parsed.value("version")},
                  {"sourceUrl", parsed.value("pageUrl")}};
    emit nexusLinkChanged();
}

bool NexusModsController::loadReaderMod(const QString& gameScopedId) {
    static const QRegularExpression numericId(QStringLiteral("^[0-9]+$"));
    if (!numericId.match(gameScopedId).hasMatch())
        return false;
    if (m_readerCache.contains(gameScopedId)) {
        ++m_readerRequestId;
        if (m_readerReply) {
            m_readerReply->abort();
            m_readerReply->deleteLater();
            m_readerReply = nullptr;
        }
        m_readerModId = gameScopedId;
        m_readerDetail = m_readerCache.value(gameScopedId);
        m_readerError.clear();
        m_readerLoading = false;
        emit readerChanged();
        return true;
    }
    if (m_readerModId == gameScopedId && m_readerLoading)
        return true;
    ++m_readerRequestId;
    if (m_readerReply) {
        m_readerReply->abort();
        m_readerReply->deleteLater();
        m_readerReply = nullptr;
    }
    m_readerModId = gameScopedId;
    m_readerDetail.clear();
    m_readerError.clear();
    m_readerLoading = true;
    emit readerChanged();
    sendReaderRequest();
    return true;
}

void NexusModsController::retryReaderMod() {
    if (m_readerModId.isEmpty())
        return;
    m_readerCache.remove(m_readerModId);
    ++m_readerRequestId;
    if (m_readerReply) {
        m_readerReply->abort();
        m_readerReply->deleteLater();
        m_readerReply = nullptr;
    }
    m_readerDetail.clear();
    m_readerError.clear();
    m_readerLoading = true;
    emit readerChanged();
    sendReaderRequest();
}

void NexusModsController::sendReaderRequest() {
    const QString modId = m_readerModId;
    QNetworkReply* reply = m_network.get(
        apiRequest(QStringLiteral("/games/%1/mods/%2").arg(QLatin1String(kGameDomain), modId)));
    m_readerReply = reply;
    const int requestId = m_readerRequestId;
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, requestId, modId] { finishReaderRequest(reply, requestId, modId); });
}

void NexusModsController::finishReaderRequest(QNetworkReply* reply, int requestId,
                                              const QString& modId) {
    const QByteArray payload = reply->readAll();
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QString networkMessage = reply->errorString();
    const auto networkError = reply->error();
    reply->deleteLater();
    if (requestId != m_readerRequestId)
        return;
    m_readerReply = nullptr;
    m_readerLoading = false;
    if (networkError != QNetworkReply::NoError || statusCode >= 400) {
        m_readerError = displayError(statusCode, networkMessage, false);
        emit readerChanged();
        return;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    const QJsonObject data = document.object().value("data").toObject();
    if (parseError.error != QJsonParseError::NoError || !document.isObject() ||
        data.value("game_scoped_id").toString().isEmpty()) {
        m_readerError = QStringLiteral("Nexus did not provide details for that mod.");
        emit readerChanged();
        return;
    }
    const QVariantMap parsed = parseModDetail(data);
    m_readerCache.insert(modId, parsed);
    m_readerDetail = parsed;
    m_readerError.clear();
    emit readerChanged();
}

QVariantList NexusModsController::nexusLinkSuggestions() const { return m_linkSuggestions; }
bool NexusModsController::nexusLinkSuggestionsLoading() const { return m_linkSuggestionsLoading; }
bool NexusModsController::nexusLinkSuggestionsSearched() const { return m_linkSuggestionsSearched; }
QString NexusModsController::nexusLinkSuggestionsError() const { return m_linkSuggestionsError; }

void NexusModsController::fetchNexusLinkSuggestions(const QString& query) {
    ++m_linkSuggestionsRequestId;
    if (m_linkSuggestionsReply) {
        m_linkSuggestionsReply->abort();
        m_linkSuggestionsReply->deleteLater();
        m_linkSuggestionsReply = nullptr;
    }
    m_linkSuggestions.clear();
    m_linkSuggestionsError.clear();
    m_linkSuggestionsSearched = false;
    m_linkSuggestionsLoading = false;
    const QString trimmed = query.trimmed();
    if (trimmed.isEmpty()) {
        emit nexusLinkChanged();
        return;
    }
    m_linkSuggestionsLoading = true;
    emit nexusLinkChanged();
    const QJsonObject body{
        {"filters", QJsonObject{{"games", QJsonArray{QString::fromLatin1(kGameDomain)}}}},
        {"query", trimmed},
        {"sort", QJsonObject{{"field", "endorsements"}, {"direction", "desc"}}},
        {"pagination", QJsonObject{{"type", "cursor"}, {"page_size", 5}}}};
    QNetworkRequest request = apiRequest(QStringLiteral("/mods/search"));
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Satchel/%1 (RDR2 mod manager)")
                          .arg(QCoreApplication::applicationVersion()));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    if (!m_apiKey.isEmpty())
        request.setRawHeader("apikey", m_apiKey.toUtf8());
    const int requestId = m_linkSuggestionsRequestId;
    QNetworkReply* reply =
        m_network.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    m_linkSuggestionsReply = reply;
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, requestId] { finishNexusLinkSuggestions(reply, requestId); });
}

void NexusModsController::finishNexusLinkSuggestions(QNetworkReply* reply, int requestId) {
    const QByteArray payload = reply->readAll();
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QString networkMessage = reply->errorString();
    const auto networkError = reply->error();
    reply->deleteLater();
    m_linkSuggestionsReply = nullptr;
    if (requestId != m_linkSuggestionsRequestId)
        return;
    m_linkSuggestionsLoading = false;
    m_linkSuggestionsSearched = true;
    if (networkError != QNetworkReply::NoError || statusCode >= 400) {
        m_linkSuggestionsError = displayError(statusCode, networkMessage, !m_apiKey.isEmpty());
        emit nexusLinkChanged();
        return;
    }
    const QJsonDocument document = QJsonDocument::fromJson(payload);
    if (!document.isObject()) {
        m_linkSuggestionsError =
            QStringLiteral("Nexus Mods returned an unreadable response. Try again.");
        emit nexusLinkChanged();
        return;
    }
    for (const auto& value : document.object().value("data").toObject().value("mods").toArray()) {
        if (!value.isObject())
            continue;
        const QVariantMap parsed = searchMod(value.toObject());
        if (parsed.value("gameScopedId").toString().isEmpty())
            continue;
        m_linkSuggestions.append(QVariantMap{{"modId", parsed.value("gameScopedId")},
                                             {"name", parsed.value("name")},
                                             {"author", parsed.value("author")},
                                             {"version", parsed.value("version")},
                                             {"summary", parsed.value("summary")},
                                             {"thumbnailUrl", parsed.value("thumbnailUrl")},
                                             {"pageUrl", parsed.value("pageUrl")}});
        if (m_linkSuggestions.size() >= 5)
            break;
    }
    emit nexusLinkChanged();
}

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

void NexusModsController::showModDetails(int index) {
    if (index < 0 || index >= m_mods.size())
        return;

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
    if (!m_downloadActive) {
        m_downloadError.clear();
        m_downloadMetadata.clear();
        emit downloadStateChanged();
    }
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
    if (!m_downloadActive) {
        m_downloadError.clear();
        m_downloadMetadata.clear();
        emit downloadStateChanged();
    }
    m_detailActive = true;
    m_detailLoading = true;
    m_filesLoading = false;
    m_expandFileGroupsForUpdateCheck = true;
    emit detailStateChanged();
    sendDetailRequests();
    return true;
}

void NexusModsController::closeModDetails() {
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
                QStringLiteral("File versions need a Nexus API key. Add yours at the top of "
                               "Discovery."));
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

    m_detail = parseModDetail(data, m_detail.value("summary").toString());
    m_selectedPageUrl = m_detail.value("pageUrl").toString();
    m_filesLoading = true;
    emit detailStateChanged();

    if (m_apiKey.isEmpty()) {
        m_expandFileGroupsForUpdateCheck = false;
        m_filesLoading = false;
        m_filesError =
            QStringLiteral("File and version details need a Nexus API key. Add yours at the top "
                           "of Discovery; public browsing and mod descriptions remain available.");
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
