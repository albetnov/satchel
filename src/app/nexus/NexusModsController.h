#pragma once

#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QVariantList>
#include <QVariantMap>
#include <memory>
#include <utility>

#include "DownloadLibraryStore.h"

class AppDatabase;
class SecretStore;
class QJsonObject;
class QNetworkReply;
class QUrl;

class NexusModsController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList mods READ mods NOTIFY modsChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(bool hasMore READ hasMore NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(bool showingTrending READ showingTrending NOTIFY stateChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY stateChanged)
    Q_PROPERTY(bool detailActive READ detailActive NOTIFY detailStateChanged)
    Q_PROPERTY(bool detailLoading READ detailLoading NOTIFY detailStateChanged)
    Q_PROPERTY(bool filesLoading READ filesLoading NOTIFY detailStateChanged)
    Q_PROPERTY(bool fileApiKeyAvailable READ fileApiKeyAvailable NOTIFY apiKeyStateChanged)
    Q_PROPERTY(bool apiKeyValidating READ apiKeyValidating NOTIFY apiKeyStateChanged)
    Q_PROPERTY(QString apiKeyError READ apiKeyError NOTIFY apiKeyStateChanged)
    Q_PROPERTY(QString detailError READ detailError NOTIFY detailStateChanged)
    Q_PROPERTY(QString filesError READ filesError NOTIFY detailStateChanged)
    Q_PROPERTY(QVariantMap detail READ detail NOTIFY detailStateChanged)
    Q_PROPERTY(QVariantList fileGroups READ fileGroups NOTIFY detailStateChanged)
    Q_PROPERTY(bool downloadActive READ downloadActive NOTIFY downloadStateChanged)
    Q_PROPERTY(bool waitingForNxm READ waitingForNxm NOTIFY downloadStateChanged)
    Q_PROPERTY(double downloadProgress READ downloadProgress NOTIFY downloadStateChanged)
    Q_PROPERTY(QString downloadError READ downloadError NOTIFY downloadStateChanged)
    Q_PROPERTY(QVariantMap downloadMetadata READ downloadMetadata NOTIFY downloadStateChanged)
    Q_PROPERTY(QVariantList downloadQueue READ downloadQueue NOTIFY downloadStateChanged)
    Q_PROPERTY(QVariantList downloadLibrary READ downloadLibrary NOTIFY downloadStateChanged)
    Q_PROPERTY(QString archiveCleanupMode READ archiveCleanupMode NOTIFY downloadStateChanged)
    Q_PROPERTY(
        bool dependencyDownloadPending READ dependencyDownloadPending NOTIFY downloadStateChanged)
    Q_PROPERTY(QVariantList nexusLinkSuggestions READ nexusLinkSuggestions NOTIFY nexusLinkChanged)
    Q_PROPERTY(
        bool nexusLinkSuggestionsLoading READ nexusLinkSuggestionsLoading NOTIFY nexusLinkChanged)
    Q_PROPERTY(
        bool nexusLinkSuggestionsSearched READ nexusLinkSuggestionsSearched NOTIFY nexusLinkChanged)
    Q_PROPERTY(
        QString nexusLinkSuggestionsError READ nexusLinkSuggestionsError NOTIFY nexusLinkChanged)
    Q_PROPERTY(bool nexusLinkLoading READ nexusLinkLoading NOTIFY nexusLinkChanged)
    Q_PROPERTY(QVariantMap nexusLinkInfo READ nexusLinkInfo NOTIFY nexusLinkChanged)
    Q_PROPERTY(QString nexusLinkError READ nexusLinkError NOTIFY nexusLinkChanged)
    Q_PROPERTY(bool readerLoading READ readerLoading NOTIFY readerChanged)
    Q_PROPERTY(QString readerError READ readerError NOTIFY readerChanged)
    Q_PROPERTY(QVariantMap readerDetail READ readerDetail NOTIFY readerChanged)
    Q_PROPERTY(QString readerModId READ readerModId NOTIFY readerChanged)
    Q_PROPERTY(bool updatesChecking READ updatesChecking NOTIFY updatesChanged)
    Q_PROPERTY(QString updatesCheckedAt READ updatesCheckedAt NOTIFY updatesChanged)
    Q_PROPERTY(QString updatesError READ updatesError NOTIFY updatesChanged)
    Q_PROPERTY(QVariantList updateResults READ updateResults NOTIFY updatesChanged)
    Q_PROPERTY(int updatesCheckedCount READ updatesCheckedCount NOTIFY updatesChanged)
    Q_PROPERTY(int updatesTotalCount READ updatesTotalCount NOTIFY updatesChanged)

  public:
    explicit NexusModsController(QString settingsFilePath, AppDatabase& database,
                                 SecretStore* secretStore = nullptr, QObject* parent = nullptr);

    QVariantList mods() const;
    bool loading() const;
    bool hasMore() const;
    QString error() const;
    bool showingTrending() const;
    int totalCount() const;
    bool detailActive() const;
    bool detailLoading() const;
    bool filesLoading() const;
    bool fileApiKeyAvailable() const;
    bool apiKeyValidating() const;
    QString apiKeyError() const;
    QString detailError() const;
    QString filesError() const;
    QVariantMap detail() const;
    QVariantList fileGroups() const;
    bool downloadActive() const;
    bool waitingForNxm() const;
    double downloadProgress() const;
    QString downloadError() const;
    QVariantMap downloadMetadata() const;
    QVariantList downloadQueue() const;
    QVariantList downloadLibrary() const;
    QString archiveCleanupMode() const;
    bool dependencyDownloadPending() const;
    QVariantList nexusLinkSuggestions() const;
    bool nexusLinkSuggestionsLoading() const;
    bool nexusLinkSuggestionsSearched() const;
    QString nexusLinkSuggestionsError() const;
    bool nexusLinkLoading() const;
    QVariantMap nexusLinkInfo() const;
    QString nexusLinkError() const;
    bool readerLoading() const;
    QString readerError() const;
    QVariantMap readerDetail() const;
    QString readerModId() const;
    bool updatesChecking() const;
    QString updatesCheckedAt() const;
    QString updatesError() const;
    QVariantList updateResults() const;
    int updatesCheckedCount() const;
    int updatesTotalCount() const;

    Q_INVOKABLE void loadTrending();
    Q_INVOKABLE void loadBrowse(const QString& sortField);
    Q_INVOKABLE void search(const QString& query, const QVariant& sortField);
    Q_INVOKABLE void loadMore();
    Q_INVOKABLE bool openModPage(int index) const;
    Q_INVOKABLE bool openSelectedModPage() const;
    Q_INVOKABLE void showModDetails(int index);
    Q_INVOKABLE bool showModDetailsById(const QString& gameScopedId, const QString& fileId);
    Q_INVOKABLE void closeModDetails();
    Q_INVOKABLE void retryModDetails();
    Q_INVOKABLE void toggleFileVersions(int index);
    Q_INVOKABLE void downloadFileVersion(const QVariantMap& version);
    Q_INVOKABLE bool handleNxmUrl(const QString& rawUrl);
    Q_INVOKABLE void saveApiKey(const QString& key);
    Q_INVOKABLE void clearApiKey();
    Q_INVOKABLE void downloadScriptHook();
    Q_INVOKABLE void cancelDownload();
    Q_INVOKABLE void cancelQueuedDownload(const QString& jobId);
    Q_INVOKABLE void retryLibraryDownload(const QString& entryId);
    Q_INVOKABLE bool deleteLibraryDownload(const QString& entryId);
    Q_INVOKABLE void setArchiveCleanupMode(const QString& mode);
    Q_INVOKABLE bool markLibraryArchiveInstalled(const QString& entryId);
    Q_INVOKABLE QVariantMap cleanupLibraryArchives(const QVariantList& entryIds);
    Q_INVOKABLE void reviewLibraryDownload(const QString& entryId);
    Q_INVOKABLE void checkForUpdates(const QVariantList& installedMods);
    Q_INVOKABLE void cancelUpdateCheck();
    Q_INVOKABLE QVariantMap nexusUpdateForMod(const QString& modKey) const;
    Q_INVOKABLE void fetchNexusLinkInfo(const QString& url);
    Q_INVOKABLE void fetchNexusLinkSuggestions(const QString& query);
    Q_INVOKABLE bool loadReaderMod(const QString& gameScopedId);
    Q_INVOKABLE void retryReaderMod();
    Q_INVOKABLE bool openSelectedModFilesPage() const;
    void showVisualReviewSample();
    void showVisualReviewDownloadsSample();
    void showVisualReviewSearchSample();
    void showVisualReviewErrorSample();
    void showVisualReviewDetailSample();
    void showVisualReviewReaderSample(
        const QString& modId = QStringLiteral("1"),
        const QString& modName = QStringLiteral("Sample: Frontier Horses"));

  signals:
    void modsChanged();
    void stateChanged();
    void detailStateChanged();
    void downloadStateChanged();
    void nxmLinkHandled(const QString& message);
    void downloadNotice(const QString& message, const QString& entryId);
    void packageReady(const QString& stagedPath, const QVariantMap& metadata);
    void saveReady(const QString& stagedPath, const QVariantMap& metadata);
    void dependencyArchiveDownloaded(const QString& stagedPath, const QVariantMap& metadata);
    void apiKeyStateChanged();
    void updatesChanged();
    void nexusLinkChanged();
    void readerChanged();

  private:
    void sendTrendingRequest();
    void sendSearchRequest(bool append);
    void finishRequest(QNetworkReply* reply, int requestId, bool append, bool trending);
    void sendDetailRequests();
    void finishModDetailRequest(QNetworkReply* reply, int detailRequestId);
    void finishFileGroupsRequest(QNetworkReply* reply, int detailRequestId);
    void sendFileVersionsRequest(const QString& fileId, int detailRequestId);
    void finishFileVersionsRequest(QNetworkReply* reply, const QString& fileId,
                                   int detailRequestId);
    void cancelDetailRequests();
    void setError(const QString& message);
    QVariantMap searchMod(const QJsonObject& item) const;
    QVariantMap trendingMod(const QJsonObject& item) const;
    QVariantMap parseModDetail(const QJsonObject& item, const QString& summaryFallback = {}) const;
    QVariantMap parseFileGroup(const QJsonObject& item) const;
    QVariantMap parseFileVersion(const QJsonObject& item) const;
    void setDetailError(const QString& message);
    void beginDownload(const QString& modId, const QString& versionId, const QString& fileId,
                       const QVariantMap& version, const QString& sourceUrl, bool forDependency,
                       const QString& nxmKey = {}, const QString& nxmExpires = {},
                       bool forSave = false);
    void startNxmTitleResolution();
    void finishNxmTitleResolution(QNetworkReply* reply, int requestId);
    void finishScriptHookDetail(QNetworkReply* reply, int requestId);
    void finishScriptHookFiles(QNetworkReply* reply, int requestId);
    void finishScriptHookVersions(QNetworkReply* reply, int requestId);
    void requestDownloadLink(const QString& key = {}, const QString& expires = {});
    void startArchiveDownload(const QUrl& url);
    void finishDownloadLinkRequest(QNetworkReply* reply, int downloadRequestId);
    void finishArchiveDownload(QNetworkReply* reply, int downloadRequestId);
    void setDownloadError(const QString& message);
    void failActiveJob(const QString& message);
    void writeDownloadData();
    void finishApiKeyValidation(QNetworkReply* reply);
    void finishNexusLinkInfo(QNetworkReply* reply, int requestId, const QString& modId);
    void finishNexusLinkSuggestions(QNetworkReply* reply, int requestId);
    void sendReaderRequest();
    void finishReaderRequest(QNetworkReply* reply, int requestId, const QString& modId);

    struct DownloadJob {
        QString id;
        QString modId;
        QString versionId;
        QString fileId;
        QString sourceUrl;
        QVariantMap version;
        bool forDependency = false;
        bool forSave = false;
        bool scriptHook = false;
        QString name;
        QString nxmKey;
        QString nxmExpires;
        bool nxmTitlePending = false;
    };
    bool isDownloadQueuedOrActive(const QString& modId, const QString& versionId) const;
    QVariantMap downloadedLibraryEntry(const QString& modId, const QString& versionId) const;
    void enqueueDownload(const DownloadJob& job);
    void startNextDownload();
    void startJob(const DownloadJob& job);
    void startScriptHookResolution();
    QVariantMap jobEntry(const DownloadJob& job, const QString& state) const;
    QString downloadLibraryDir() const;
    void loadDownloadLibrary();
    void saveDownloadLibrary() const;
    std::pair<QString, QString> moveDownloadToLibrary(const QString& stagedPath,
                                                      const QVariantMap& metadata);
    void recordFailedLibraryEntry(const QString& message);
    QVariantMap libraryMetadata(const QVariantMap& entry) const;
    void advanceUpdateCheck();
    void finishUpdateStepError(const QString& message);
    void finishUpdateVersions(const QVariantList& versions);

    QNetworkAccessManager m_network;
    QString m_settingsFilePath;
    SecretStore* m_secretStore = nullptr;
    DownloadLibraryStore m_libraryStore;
    QString m_apiKey;
    QString m_pendingApiKey;
    QString m_apiKeyError;
    bool m_apiKeyValidating = false;
    QPointer<QNetworkReply> m_apiKeyValidationReply;
    QPointer<QNetworkReply> m_reply;
    QPointer<QNetworkReply> m_modDetailReply;
    QPointer<QNetworkReply> m_fileGroupsReply;
    QHash<QString, QPointer<QNetworkReply>> m_fileVersionReplies;
    QPointer<QNetworkReply> m_downloadLinkReply;
    QPointer<QNetworkReply> m_downloadReply;
    QPointer<QNetworkReply> m_nxmTitleReply;
    QPointer<QNetworkReply> m_dependencyDetailReply;
    QPointer<QNetworkReply> m_dependencyFilesReply;
    QPointer<QNetworkReply> m_dependencyVersionsReply;
    QString m_dependencyFileGroupName;
    bool m_downloadForDependency = false;
    bool m_downloadForSave = false;
    QTemporaryDir m_downloadStaging;
    std::unique_ptr<QSaveFile> m_downloadFile;
    QVariantMap m_downloadMetadata;
    QString m_downloadError;
    QString m_downloadPath;
    QString m_downloadWriteError;
    int m_downloadRequestId = 0;
    int m_downloadRetryCount = 0;
    bool m_waitingForNxm = false;
    qint64 m_downloadReceived = 0;
    qint64 m_downloadTotal = 0;
    QVariantList m_mods;
    QVariantMap m_detail;
    QVariantList m_fileGroups;
    QString m_error;
    QString m_detailError;
    QString m_filesError;
    QString m_detailGameScopedId;
    QString m_selectedPageUrl;
    QString m_updateCheckFileId;
    QString m_query;
    QString m_sortField = QStringLiteral("endorsements");
    QString m_nextCursor;
    int m_totalCount = 0;
    int m_requestId = 0;
    int m_detailRequestId = 0;
    bool m_loading = false;
    bool m_showingTrending = true;
    bool m_detailActive = false;
    bool m_detailLoading = false;
    bool m_filesLoading = false;
    bool m_downloadActive = false;
    bool m_expandFileGroupsForUpdateCheck = false;
    QList<DownloadJob> m_pendingJobs;
    DownloadJob m_activeJob;
    bool m_hasActiveJob = false;
    QVariantList m_libraryEntries;
    QString m_archiveCleanupMode = QStringLiteral("confirm");
    bool m_updatesChecking = false;
    QString m_updatesCheckedAt;
    QString m_updatesError;
    QVariantList m_updateResults;
    QVariantList m_updatePendingMods;
    QVariantMap m_updateCurrent;
    int m_updatesCheckedCount = 0;
    int m_updatesTotalCount = 0;
    int m_updateRequestId = 0;
    QPointer<QNetworkReply> m_updateDetailReply;
    QPointer<QNetworkReply> m_updateFilesReply;
    QPointer<QNetworkReply> m_updateVersionsReply;
    QPointer<QNetworkReply> m_linkInfoReply;
    QPointer<QNetworkReply> m_linkSuggestionsReply;
    int m_linkSuggestionsRequestId = 0;
    QVariantList m_linkSuggestions;
    bool m_linkSuggestionsLoading = false;
    bool m_linkSuggestionsSearched = false;
    QString m_linkSuggestionsError;
    int m_linkInfoRequestId = 0;
    bool m_linkInfoLoading = false;
    QVariantMap m_linkInfo;
    QString m_linkInfoError;
    QPointer<QNetworkReply> m_readerReply;
    int m_readerRequestId = 0;
    QString m_readerModId;
    QString m_readerError;
    QVariantMap m_readerDetail;
    bool m_readerLoading = false;
    QHash<QString, QVariantMap> m_readerCache;
    std::unique_ptr<QTemporaryDir> m_sampleLibraryDir;
};
