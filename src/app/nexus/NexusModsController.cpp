#include "NexusModsController.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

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

QString safeNexusPage(const QString& rawUrl) {
    const QUrl url(rawUrl);
    const QString host = url.host().toLower();
    if (url.scheme() != QStringLiteral("https") ||
        (host != QStringLiteral("www.nexusmods.com") && host != QStringLiteral("nexusmods.com")) ||
        !url.path().startsWith(QStringLiteral("/reddeadredemption2/mods/")))
        return {};
    return url.toString(QUrl::FullyEncoded);
}

QString displayError(int statusCode, const QString& networkMessage) {
    if (statusCode == 429)
        return QStringLiteral("Nexus Mods is rate limiting requests. Wait a moment, then retry.");
    if (statusCode == 401)
        return QStringLiteral(
            "Nexus rejected the request. Public browsing needs no API key; retry in a moment.");
    if (statusCode == 403 || statusCode == 451)
        return QStringLiteral("Nexus Mods restricted this request. It may require age verification "
                              "or account access.");
    if (statusCode == 404)
        return QStringLiteral(
            "Nexus could not find the RDR 2 catalog. Check the game domain in the API.");
    if (statusCode >= 500)
        return QStringLiteral("Nexus Mods is temporarily unavailable. Try again later.");
    if (statusCode > 0)
        return QStringLiteral("Nexus Mods returned HTTP %1. Try again later.").arg(statusCode);
    return QStringLiteral("Could not reach Nexus Mods: %1").arg(networkMessage);
}
} // namespace

NexusModsController::NexusModsController(QObject* parent) : QObject(parent) {}

QVariantList NexusModsController::mods() const { return m_mods; }
bool NexusModsController::loading() const { return m_loading; }
bool NexusModsController::hasMore() const { return !m_nextCursor.isEmpty() && !m_showingTrending; }
QString NexusModsController::error() const { return m_error; }
bool NexusModsController::showingTrending() const { return m_showingTrending; }
int NexusModsController::totalCount() const { return m_totalCount; }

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

void NexusModsController::sendTrendingRequest() {
    const QUrl url(QStringLiteral("%1/games/%2/trending-mods").arg(kApiBase, kGameDomain));
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Satchel/%1 (RDR2 mod manager)")
                          .arg(QCoreApplication::applicationVersion()));
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(20000);
    QNetworkReply* reply = m_network.get(request);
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
    QJsonObject body{{"query", m_query},
                     {"filters", filters},
                     {"sort", QJsonObject{{"field", m_sortField}, {"direction", "desc"}}},
                     {"pagination", pagination}};
    QNetworkRequest request(QUrl(QStringLiteral("%1/mods/search").arg(kApiBase)));
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Satchel/%1 (RDR2 mod manager)")
                          .arg(QCoreApplication::applicationVersion()));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(20000);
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
    const QString id = item.value("game_scoped_id").toString();
    return {{"name", item.value("name").toString()},
            {"summary", item.value("summary").toString()},
            {"author", authorName(item.value("author"))},
            {"version", item.value("version").toString()},
            {"category", categoryName(item.value("category"))},
            {"downloads", item.value("downloads").toVariant()},
            {"endorsements", item.value("endorsements").toVariant()},
            {"thumbnailUrl", item.value("thumbnail_url").toString()},
            {"pageUrl", QStringLiteral("https://www.nexusmods.com/%1/mods/%2")
                            .arg(QLatin1String(kGameDomain), id)},
            {"trending", false}};
}

QVariantMap NexusModsController::trendingMod(const QJsonObject& item) const {
    const QString pageUrl = safeNexusPage(item.value("mod_page_url").toString());
    return {{"name", item.value("name").toString()},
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
