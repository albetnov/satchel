#include "NexusModsController.h"

#include <QDir>
#include <QFile>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QTextDocument>
#include <QUrl>

namespace {
QString plainDescription(const QString& rawDescription) {
    QTextDocument document;
    document.setHtml(rawDescription);
    return document.toPlainText().trimmed();
}

QVariantMap visualReviewDetailSample(const QString& pageUrl, const QString& modName) {
    const QString descriptionHtml =
        QStringLiteral(
            R"(<span style="font-family:'Fira Sans Condensed';font-size:24px;font-weight:700;">)") +
        modName.toHtmlEscaped() + QStringLiteral("</span><br>") +
        QStringLiteral(
            "A longer mod description for visual review with <b>bold</b> and <i>italic</i> "
            "text.<br><br>"
            "Requirements:<br>• A fictional visual-review entry<br>• Another fictional "
            "entry<br>"
            R"(<p align="center" style="margin-top:8px;margin-bottom:4px;"><span style="font-family:'Fira Sans Condensed';font-size:24px;font-weight:700;">Sample compatibility</span></p>)"
            "Sample centered heading paragraph with enough text to show the spacing around it "
            "stays tight.<br><br>"
            R"(<span style="color:#b8b3a8;font-style:italic;">Sample quoted note from the author.</span><br><br>)"
            R"(<a href="https://www.nexusmods.com/reddeadredemption2/mods/1" style="color:#eea39a;">Sample source link</a>)");
    return {{"id", "sample-mod-id"},
            {"gameScopedId", "1"},
            {"name", modName},
            {"summary", "A fictional RDR 2 horse appearance and handling mod."},
            {"description",
             plainDescription(QStringLiteral(
                 "Sample: A longer mod description for visual review.<br /><br />"
                 "This fictional listing demonstrates how Nexus details read in Satchel.<br />"
                 "Requirements: a fictional visual-review entry."))},
            {"descriptionHtml", descriptionHtml},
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
            {"pageUrl", pageUrl}};
}
} // namespace

void NexusModsController::showVisualReviewSample() {
    m_apiKey.clear();
    m_apiKeyError.clear();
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
    emit apiKeyStateChanged();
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
    m_apiKey = QStringLiteral("visual-review-sample-key");
    m_apiKeyError.clear();
    emit apiKeyStateChanged();
    ++m_detailRequestId;
    cancelDetailRequests();
    m_detailActive = true;
    m_detailLoading = false;
    m_filesLoading = false;
    m_detailError.clear();
    m_filesError.clear();
    m_detailGameScopedId = QStringLiteral("1");
    m_selectedPageUrl = QStringLiteral("https://www.nexusmods.com/reddeadredemption2/mods/1");
    m_detail =
        visualReviewDetailSample(m_selectedPageUrl, QStringLiteral("Sample: Frontier Horses"));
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

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
void NexusModsController::showVisualReviewReaderSample(const QString& modId,
                                                       const QString& modName) {
    const QString pageUrl =
        QStringLiteral("https://www.nexusmods.com/reddeadredemption2/mods/%1").arg(modId);
    QVariantMap sample = visualReviewDetailSample(pageUrl, modName);
    sample.insert("gameScopedId", modId);
    ++m_readerRequestId;
    if (m_readerReply) {
        m_readerReply->abort();
        m_readerReply->deleteLater();
        m_readerReply = nullptr;
    }
    m_readerModId = modId;
    m_readerDetail = sample;
    m_readerLoading = false;
    m_readerError.clear();
    m_readerCache.insert(modId, sample);
    emit readerChanged();
}

void NexusModsController::showVisualReviewDownloadsSample() {
    m_sampleLibraryDir = std::make_unique<QTemporaryDir>();
    if (m_sampleLibraryDir->isValid()) {
        qputenv("SATCHEL_DOWNLOAD_LIBRARY_DIR", m_sampleLibraryDir->path().toUtf8());
        QFile sampleArchive(
            QDir(m_sampleLibraryDir->path()).filePath(QStringLiteral("SampleMod.zip")));
        if (sampleArchive.open(QIODevice::WriteOnly))
            sampleArchive.write(QByteArray(2048, 'x'));
        QFile sampleSave(
            QDir(m_sampleLibraryDir->path()).filePath(QStringLiteral("SampleSave.zip")));
        if (sampleSave.open(QIODevice::WriteOnly))
            sampleSave.write(QByteArray(1024, 's'));
    }
    m_libraryEntries = {
        QVariantMap{{"id", "sample-entry-1"},
                    {"path", "SampleMod.zip"},
                    {"fileName", "SampleMod.zip"},
                    {"version", "1.2"},
                    {"fileGroupName", "Main Files"},
                    {"modId", "123"},
                    {"fileId", "456"},
                    {"versionId", "789"},
                    {"purpose", "mod"},
                    {"state", "downloaded"},
                    {"installed", true},
                    {"error", ""},
                    {"sizeBytes", 2048},
                    {"scriptHook", false},
                    {"downloadedAt", "2026-02-01T10:00:00Z"}},
        QVariantMap{{"id", "sample-entry-save"},
                    {"path", "SampleSave.zip"},
                    {"fileName", "SampleSave.zip"},
                    {"version", "1.0"},
                    {"fileGroupName", "Sample save game"},
                    {"modId", "195"},
                    {"fileId", "889438"},
                    {"versionId", "658"},
                    {"purpose", "save"},
                    {"state", "downloaded"},
                    {"installed", false},
                    {"error", ""},
                    {"sizeBytes", 1024},
                    {"scriptHook", false},
                    {"downloadedAt", "2026-02-01T11:00:00Z"}},
        QVariantMap{{"id", "sample-entry-2"},
                    {"path", ""},
                    {"fileName", "Sample Broken Mod.zip"},
                    {"name", "Sample Broken Mod"},
                    {"version", "2.0"},
                    {"fileGroupName", "Main Files"},
                    {"modId", "124"},
                    {"fileId", "457"},
                    {"versionId", "790"},
                    {"purpose", "mod"},
                    {"state", "failed"},
                    {"error", "Sample: Nexus Mods is temporarily unavailable. Try again later."},
                    {"sizeBytes", 0},
                    {"scriptHook", false},
                    {"downloadedAt", "2026-02-02T10:00:00Z"}}};
    m_activeJob = {};
    m_activeJob.id = QStringLiteral("sample-active");
    m_activeJob.name = QStringLiteral("Sample Big Mod");
    m_activeJob.version = {{"version", "2.0"}, {"fileGroupName", "Main Files"}};
    m_hasActiveJob = true;
    m_downloadActive = true;
    m_downloadReceived = 524288;
    m_downloadTotal = 2097152;
    DownloadJob queued;
    queued.id = QStringLiteral("sample-queued");
    queued.name = QStringLiteral("Sample Smaller Mod");
    queued.version = {{"version", "1.0"}, {"fileGroupName", "Main Files"}};
    m_pendingJobs = {queued};
    m_updateResults = {QVariantMap{{"modKey", "ASI:Sample.asi"},
                                   {"name", "Sample Ranch Effects"},
                                   {"modId", "123"},
                                   {"fileId", "456"},
                                   {"installedVersion", "1.0"},
                                   {"availableVersion", "1.1"},
                                   {"availableVersionId", "791"},
                                   {"availableUploadedAt", "2026-02-03T09:00:00Z"},
                                   {"error", ""}},
                       QVariantMap{{"modKey", "LML:lml/Sample Camp"},
                                   {"name", "Sample Camp Pack"},
                                   {"modId", "125"},
                                   {"availableVersion", ""},
                                   {"error", "Sample: Nexus could not find this mod or file."}}};
    m_updatesCheckedAt = QStringLiteral("2026-02-03T10:00:00Z");
    m_updatesCheckedCount = 3;
    m_updatesTotalCount = 3;
    emit downloadStateChanged();
    emit updatesChanged();
}
