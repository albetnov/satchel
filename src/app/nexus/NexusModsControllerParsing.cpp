#include "NexusModsController.h"

#include <QHash>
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

bool validLinkUrl(const QString& rawUrl, QString* normalized) {
    const QUrl url(rawUrl.trimmed());
    const QString scheme = url.scheme().toLower();
    if ((scheme != QStringLiteral("https") && scheme != QStringLiteral("http")) ||
        url.host().isEmpty() || !url.userInfo().isEmpty())
        return false;
    *normalized = url.toString(QUrl::FullyEncoded);
    return true;
}

QString canonicalTag(const QString& name) {
    if (name == QStringLiteral("strong"))
        return QStringLiteral("b");
    if (name == QStringLiteral("em"))
        return QStringLiteral("i");
    if (name == QStringLiteral("strike") || name == QStringLiteral("del"))
        return QStringLiteral("s");
    if (name.size() == 2 && name.at(0) == QLatin1Char('h') && name.at(1).isDigit())
        return QStringLiteral("h");
    return name;
}

// Converts Nexus BBCode to a sanitized HTML subset Qt's rich text can render.
// All author text is escaped, so the only tags in the output are the ones
// generated here; links must be plain http(s) URLs.
QString richDescription(QString rawDescription) {
    // Authors sometimes paste HTML breaks/headings instead of BBCode.
    const auto htmlTag = [](const char* pattern, const char* replacement) {
        return QPair<QRegularExpression, QString>{
            QRegularExpression(QString::fromLatin1(pattern),
                               QRegularExpression::CaseInsensitiveOption),
            QString::fromLatin1(replacement)};
    };
    const QList<QPair<QRegularExpression, QString>> htmlBreaks{
        htmlTag(R"(<br\s*/?>)", "[br]"), htmlTag(R"(<p[^>]*>)", "[p]"),
        htmlTag(R"(</p\s*>)", "[/p]"), htmlTag(R"(<h([1-6])[^>]*>)", "[h\\1]"),
        htmlTag(R"(</h[1-6]\s*>)", "[/h]")};
    for (const auto& [pattern, replacement] : htmlBreaks)
        rawDescription.replace(pattern, replacement);
    {
        // Decode entities and drop any other raw HTML tags in one pass.
        QTextDocument document;
        document.setHtml(rawDescription);
        rawDescription = document.toPlainText();
    }

    struct OpenTag {
        QString matchName;
        QString closeHtml;
        bool collectUrl = false;
        QString collected = {};
    };
    QList<OpenTag> stack;
    QString result;
    const auto escapeText = [](const QString& text) {
        return text.toHtmlEscaped()
            .replace(QStringLiteral("\r\n"), QStringLiteral("<br>"))
            .replace(QLatin1Char('\n'), QStringLiteral("<br>"))
            .replace(QLatin1Char('\r'), QStringLiteral("<br>"));
    };
    const auto linkOpen = [](const QString& url) {
        return QStringLiteral(R"(<a href="%1" style="color:#eea39a;">)").arg(url.toHtmlEscaped());
    };
    const auto finishBareUrl = [&result, &escapeText, &linkOpen](OpenTag* entry) {
        QString normalized;
        const QString text = entry->collected.trimmed();
        if (validLinkUrl(text, &normalized))
            result += linkOpen(normalized) + escapeText(text) + QStringLiteral("</a>");
        else
            result += escapeText(text);
    };
    int skipImgDepth = 0;
    qsizetype cursor = 0;
    while (cursor < rawDescription.size()) {
        const qsizetype open = rawDescription.indexOf(QLatin1Char('['), cursor);
        const qsizetype textEnd = open < 0 ? rawDescription.size() : open;
        if (textEnd > cursor && skipImgDepth == 0) {
            const QString text = rawDescription.sliced(cursor, textEnd - cursor);
            OpenTag* collecting = nullptr;
            for (OpenTag& entry : stack)
                if (entry.collectUrl)
                    collecting = &entry;
            if (collecting)
                collecting->collected += text;
            else
                result += escapeText(text);
        }
        if (open < 0)
            break;
        const qsizetype close = rawDescription.indexOf(QLatin1Char(']'), open);
        if (close < 0) {
            if (skipImgDepth == 0)
                result += escapeText(rawDescription.sliced(open));
            break;
        }
        const QString token = rawDescription.sliced(open + 1, close - open - 1).trimmed();
        cursor = close + 1;
        const bool closing = token.startsWith(QLatin1Char('/'));
        const QString body = closing ? token.sliced(1).trimmed() : token;
        const qsizetype equals = body.indexOf(QLatin1Char('='));
        const QString rawName = (equals < 0 ? body : body.sliced(0, equals)).trimmed().toLower();
        const QString param = equals < 0 ? QString{} : body.sliced(equals + 1).trimmed();
        const QString name = canonicalTag(rawName);

        if (skipImgDepth > 0) {
            if (name == QStringLiteral("img"))
                skipImgDepth += closing ? -1 : 1;
            continue;
        }
        const bool collectingUrl = std::any_of(
            stack.cbegin(), stack.cend(), [](const OpenTag& entry) { return entry.collectUrl; });
        if (collectingUrl && !(closing && name == QStringLiteral("url")))
            continue;

        if (!closing && name == QStringLiteral("*")) {
            result += QStringLiteral("<br>• ");
            continue;
        }
        if (!closing && name == QStringLiteral("img")) {
            skipImgDepth = 1;
            continue;
        }

        if (closing) {
            const bool present =
                std::any_of(stack.cbegin(), stack.cend(), [&name](const OpenTag& entry) {
                    return entry.matchName == name || entry.collectUrl;
                });
            if (!present) {
                if (name == QStringLiteral("p"))
                    result += QStringLiteral("<br><br>");
                continue;
            }
            while (!stack.isEmpty()) {
                OpenTag entry = stack.takeLast();
                if (entry.collectUrl) {
                    finishBareUrl(&entry);
                    break;
                }
                result += entry.closeHtml;
                if (entry.matchName == name)
                    break;
            }
            continue;
        }

        if (name == QStringLiteral("br")) {
            result += QStringLiteral("<br>");
        } else if (name == QStringLiteral("b")) {
            result += QStringLiteral("<b>");
            stack.append({name, QStringLiteral("</b>")});
        } else if (name == QStringLiteral("i")) {
            result += QStringLiteral("<i>");
            stack.append({name, QStringLiteral("</i>")});
        } else if (name == QStringLiteral("u")) {
            result += QStringLiteral("<u>");
            stack.append({name, QStringLiteral("</u>")});
        } else if (name == QStringLiteral("s")) {
            result += QStringLiteral("<strike>");
            stack.append({name, QStringLiteral("</strike>")});
        } else if (name == QStringLiteral("h")) {
            // Absolute sizes against the 13px body text, in the condensed
            // heading face: hierarchy comes from typeface + weight + size,
            // with a single blank line separating the heading from prose.
            static const QHash<QString, int> sizes{
                {QStringLiteral("h"), 24},  {QStringLiteral("h1"), 28}, {QStringLiteral("h2"), 24},
                {QStringLiteral("h3"), 21}, {QStringLiteral("h4"), 18}, {QStringLiteral("h5"), 16},
                {QStringLiteral("h6"), 14}};
            if (!result.isEmpty()) {
                if (result.endsWith(QStringLiteral("<br><br>"))) {
                } else if (result.endsWith(QStringLiteral("<br>"))) {
                    result += QStringLiteral("<br>");
                } else {
                    result += QStringLiteral("<br><br>");
                }
            }
            result +=
                QStringLiteral(
                    R"(<span style="font-family:'Fira Sans Condensed';font-size:%1px;font-weight:700;">)")
                    .arg(sizes.value(rawName, 24));
            stack.append({name, QStringLiteral("</span><br>")});
        } else if (name == QStringLiteral("url")) {
            if (param.isEmpty()) {
                stack.append({name, {}, true, {}});
            } else {
                QString normalized;
                if (validLinkUrl(param, &normalized)) {
                    result += linkOpen(normalized);
                    stack.append({name, QStringLiteral("</a>")});
                } else {
                    stack.append({name, {}});
                }
            }
        } else if (name == QStringLiteral("quote")) {
            result += QStringLiteral(R"(<br><span style="color:#b8b3a8;font-style:italic;">)");
            stack.append({name, QStringLiteral("</span><br>")});
        } else if (name == QStringLiteral("center")) {
            // Authors commonly fake a heading with a short centered bold
            // line. Promote that pattern to a real heading size; anything
            // longer or multi-line stays a plain centered paragraph.
            const QString rest = rawDescription.sliced(cursor);
            static const QRegularExpression centeredBold(
                QStringLiteral(R"(^\s*\[b\]([^\[\]\n]{1,80}?)\[/b\]\s*\[/center\])"),
                QRegularExpression::CaseInsensitiveOption);
            static const QRegularExpression centeredPlain(
                QStringLiteral(R"(^\s*([^\[\]<>\n]{1,40}?)\s*\[/center\])"),
                QRegularExpression::CaseInsensitiveOption);
            const auto boldMatch = centeredBold.match(rest);
            const auto plainMatch = centeredPlain.match(rest);
            const QRegularExpressionMatch* pseudo =
                boldMatch.hasMatch() ? &boldMatch : (plainMatch.hasMatch() ? &plainMatch : nullptr);
            const QString pseudoText = pseudo ? pseudo->captured(1).trimmed() : QString{};
            if (pseudo && !pseudoText.isEmpty()) {
                const int pseudoSize = boldMatch.hasMatch() ? 24 : 20;
                // The paragraph is its own block, so drop redundant line
                // breaks before it; margins give a tight, predictable gap.
                while (result.endsWith(QStringLiteral("<br>")))
                    result.chop(4);
                result +=
                    QStringLiteral(
                        R"(<p align="center" style="margin-top:8px;margin-bottom:4px;"><span style="font-family:'Fira Sans Condensed';font-size:%1px;font-weight:700;">)")
                        .arg(pseudoSize) +
                    escapeText(pseudoText) + QStringLiteral("</span></p>");
                cursor += pseudo->capturedLength();
            } else {
                result += QStringLiteral(
                    R"(<p align="center" style="margin-top:8px;margin-bottom:4px;">)");
                stack.append({name, QStringLiteral("</p>")});
            }
        } else if (name == QStringLiteral("code")) {
            result += QStringLiteral(R"(<span style="font-family:monospace;">)");
            stack.append({name, QStringLiteral("</span>")});
        } else if (name == QStringLiteral("list")) {
            result += QStringLiteral("<br>");
            stack.append({name, QStringLiteral("<br>")});
        } else if (name == QStringLiteral("p")) {
            result += QStringLiteral("<br>");
            stack.append({name, QStringLiteral("<br><br>")});
        } else if (name == QStringLiteral("size")) {
            // Nexus's BBCode [size=N] uses the classic 1-6 scale (3 is body
            // text), while some authors pass a px value or a percentage.
            QString sizeText = param.trimmed();
            const bool percent = sizeText.endsWith(QLatin1Char('%'));
            if (percent)
                sizeText.chop(1);
            if (sizeText.endsWith(QStringLiteral("px"), Qt::CaseInsensitive))
                sizeText.chop(2);
            bool sizeOk = false;
            const int requested = sizeText.toInt(&sizeOk);
            int px = 0;
            if (sizeOk && requested > 0) {
                if (!percent && !param.endsWith(QStringLiteral("px"), Qt::CaseInsensitive) &&
                    requested <= 6) {
                    static constexpr int kRelativeSizes[]{0, 10, 12, 13, 20, 26, 30};
                    px = kRelativeSizes[requested];
                } else {
                    const bool asPercent = percent || requested >= 50;
                    px = qBound(10, asPercent ? qRound(13.0 * requested / 100.0) : requested, 30);
                }
            }
            if (px > 0) {
                result += QStringLiteral(R"(<span style="font-size:%1px;">)").arg(px);
                stack.append({name, QStringLiteral("</span>")});
            } else {
                stack.append({name, {}});
            }
        } else {
            // Unknown tags (color, font, tables, ...): keep the inner text,
            // drop the markup so contrast stays theme-controlled.
            stack.append({rawName, {}});
        }
    }
    while (!stack.isEmpty()) {
        OpenTag entry = stack.takeLast();
        if (entry.collectUrl)
            finishBareUrl(&entry);
        else
            result += entry.closeHtml;
    }
    // Cap consecutive breaks at one blank line.
    {
        QString normalized;
        normalized.reserve(result.size());
        int breaks = 0;
        qsizetype index = 0;
        while (index < result.size()) {
            if (QStringView(result).sliced(index).startsWith(QStringLiteral("<br>"))) {
                if (breaks < 2)
                    normalized += QStringLiteral("<br>");
                ++breaks;
                index += 4;
            } else if (result.at(index) == QLatin1Char('<')) {
                const qsizetype tagEnd = result.indexOf(QLatin1Char('>'), index);
                if (tagEnd < 0) {
                    normalized += result.sliced(index);
                    break;
                }
                const QString tag = result.sliced(index, tagEnd - index + 1);
                normalized += tag;
                if (tag.startsWith(QStringLiteral("<p")) || tag.startsWith(QStringLiteral("</p")))
                    breaks = 0;
                index = tagEnd + 1;
            } else {
                const qsizetype textEnd = result.indexOf(QLatin1Char('<'), index);
                const qsizetype runEnd = textEnd < 0 ? result.size() : textEnd;
                const QString text = result.sliced(index, runEnd - index);
                if (!text.trimmed().isEmpty())
                    breaks = 0;
                normalized += text;
                index = runEnd;
            }
        }
        result = std::move(normalized);
    }
    // A block paragraph already starts a new line and carries its own
    // margins; explicit breaks beside or inside it would stack into large
    // gaps. Empty centered tags would otherwise leave blank paragraphs.
    result.replace(QRegularExpression(QStringLiteral("(<p\\b[^>]*>)\\s*(?:<br>\\s*)+")),
                   QStringLiteral("\\1"));
    result.replace(QRegularExpression(QStringLiteral("(?:<br>\\s*)+(</p>)")),
                   QStringLiteral("\\1"));
    result.replace(QRegularExpression(QStringLiteral(
                       "(?:\\s*<br>\\s*)(?=(?:</(?:b|i|u|s|strike|span|a)>\\s*)*</p>)")),
                   QStringLiteral(""));
    result.replace(QRegularExpression(QStringLiteral("(?:<br>\\s*)+(?=<p\\b)")),
                   QStringLiteral(""));
    result.replace(QRegularExpression(QStringLiteral("</p>\\s*(?:<br>\\s*)+")),
                   QStringLiteral("</p>"));
    result.replace(QRegularExpression(QStringLiteral("<p\\b[^>]*>\\s*</p>")), QStringLiteral(""));
    result.replace(QRegularExpression(QStringLiteral("^(<br>)+")), QStringLiteral(""));
    result.replace(QRegularExpression(QStringLiteral("(<br>)+$")), QStringLiteral(""));
    return result;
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

QVariantMap NexusModsController::parseModDetail(const QJsonObject& item,
                                                const QString& summaryFallback) const {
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
            {"summary", item.value("summary").toString(summaryFallback)},
            {"description", plainDescription(item.value("description").toString())},
            {"descriptionHtml", richDescription(item.value("description").toString())},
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
