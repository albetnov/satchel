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

  public:
    explicit NexusModsController(QString settingsFilePath, QObject* parent = nullptr);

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
    Q_INVOKABLE bool openSelectedModFilesPage() const;
    void showVisualReviewSample();
    void showVisualReviewSearchSample();
    void showVisualReviewErrorSample();
    void showVisualReviewDetailSample();

  signals:
    void modsChanged();
    void stateChanged();
    void detailStateChanged();
    void downloadStateChanged();
    void nxmLinkHandled(const QString& message);
    void packageReady(const QString& stagedPath, const QVariantMap& metadata);
    void dependencyArchiveDownloaded(const QString& stagedPath, const QVariantMap& metadata);
    void apiKeyStateChanged();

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
    QVariantMap parseModDetail(const QJsonObject& item) const;
    QVariantMap parseFileGroup(const QJsonObject& item) const;
    QVariantMap parseFileVersion(const QJsonObject& item) const;
    void setDetailError(const QString& message);
    void beginDownload(const QString& modId, const QString& versionId, const QString& fileId,
                       const QVariantMap& version, const QString& sourceUrl, bool forDependency);
    void finishScriptHookDetail(QNetworkReply* reply, int requestId);
    void finishScriptHookFiles(QNetworkReply* reply, int requestId);
    void finishScriptHookVersions(QNetworkReply* reply, int requestId);
    void requestDownloadLink(const QString& key = {}, const QString& expires = {});
    void startArchiveDownload(const QUrl& url);
    void finishDownloadLinkRequest(QNetworkReply* reply, int downloadRequestId);
    void finishArchiveDownload(QNetworkReply* reply, int downloadRequestId);
    void setDownloadError(const QString& message);
    void writeDownloadData();
    void finishApiKeyValidation(QNetworkReply* reply);

    QNetworkAccessManager m_network;
    QString m_settingsFilePath;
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
    QPointer<QNetworkReply> m_dependencyDetailReply;
    QPointer<QNetworkReply> m_dependencyFilesReply;
    QPointer<QNetworkReply> m_dependencyVersionsReply;
    QString m_dependencyFileGroupName;
    bool m_downloadForDependency = false;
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
};
