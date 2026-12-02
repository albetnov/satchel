#include "NexusModsController.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTextDocument>
#include <QUrl>

namespace {
constexpr auto kGameDomain = "reddeadredemption2";

QString categoryName(const QJsonValue& value) {
    return value.isObject() ? value.toObject().value("name").toString() : value.toString();
}

QString safeImageUrl(const QString& rawUrl) {
    const QUrl url(rawUrl);
    if (url.scheme() != QStringLiteral("https") || url.host().isEmpty() ||
        !url.userInfo().isEmpty())
        return {};
    return url.toString(QUrl::FullyEncoded);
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
} // namespace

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
