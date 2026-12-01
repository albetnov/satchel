#pragma once

#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QVariantList>
#include <QVariantMap>

class QJsonObject;
class QNetworkReply;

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
    Q_PROPERTY(bool fileApiKeyAvailable READ fileApiKeyAvailable CONSTANT)
    Q_PROPERTY(QString detailError READ detailError NOTIFY detailStateChanged)
    Q_PROPERTY(QString filesError READ filesError NOTIFY detailStateChanged)
    Q_PROPERTY(QVariantMap detail READ detail NOTIFY detailStateChanged)
    Q_PROPERTY(QVariantList fileGroups READ fileGroups NOTIFY detailStateChanged)

  public:
    explicit NexusModsController(QObject* parent = nullptr);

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
    QString detailError() const;
    QString filesError() const;
    QVariantMap detail() const;
    QVariantList fileGroups() const;

    Q_INVOKABLE void loadTrending();
    Q_INVOKABLE void search(const QString& query, const QVariant& sortField);
    Q_INVOKABLE void loadMore();
    Q_INVOKABLE bool openModPage(int index) const;
    Q_INVOKABLE bool openSelectedModPage() const;
    Q_INVOKABLE void showModDetails(int index);
    Q_INVOKABLE void closeModDetails();
    Q_INVOKABLE void retryModDetails();
    Q_INVOKABLE void toggleFileVersions(int index);
    void showVisualReviewSample();
    void showVisualReviewSearchSample();
    void showVisualReviewErrorSample();
    void showVisualReviewDetailSample();

  signals:
    void modsChanged();
    void stateChanged();
    void detailStateChanged();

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

    QNetworkAccessManager m_network;
    QString m_apiKey;
    QPointer<QNetworkReply> m_reply;
    QPointer<QNetworkReply> m_modDetailReply;
    QPointer<QNetworkReply> m_fileGroupsReply;
    QHash<QString, QPointer<QNetworkReply>> m_fileVersionReplies;
    QVariantList m_mods;
    QVariantMap m_detail;
    QVariantList m_fileGroups;
    QString m_error;
    QString m_detailError;
    QString m_filesError;
    QString m_detailGameScopedId;
    QString m_selectedPageUrl;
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
};
