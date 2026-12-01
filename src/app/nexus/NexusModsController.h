#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QVariantList>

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

  public:
    explicit NexusModsController(QObject* parent = nullptr);

    QVariantList mods() const;
    bool loading() const;
    bool hasMore() const;
    QString error() const;
    bool showingTrending() const;
    int totalCount() const;

    Q_INVOKABLE void loadTrending();
    Q_INVOKABLE void search(const QString& query, const QVariant& sortField);
    Q_INVOKABLE void loadMore();
    Q_INVOKABLE bool openModPage(int index) const;
    void showVisualReviewSample();
    void showVisualReviewSearchSample();
    void showVisualReviewErrorSample();

  signals:
    void modsChanged();
    void stateChanged();

  private:
    void sendTrendingRequest();
    void sendSearchRequest(bool append);
    void finishRequest(QNetworkReply* reply, int requestId, bool append, bool trending);
    void setError(const QString& message);
    QVariantMap searchMod(const QJsonObject& item) const;
    QVariantMap trendingMod(const QJsonObject& item) const;

    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_reply;
    QVariantList m_mods;
    QString m_error;
    QString m_query;
    QString m_sortField = QStringLiteral("endorsements");
    QString m_nextCursor;
    int m_totalCount = 0;
    int m_requestId = 0;
    bool m_loading = false;
    bool m_showingTrending = true;
};
