#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QVariantList>

class ModFileController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString iniPath READ iniPath NOTIFY iniChanged)
    Q_PROPERTY(QString iniText READ iniText NOTIFY iniChanged)
    Q_PROPERTY(QVariantList iniSections READ iniSections NOTIFY iniChanged)
    Q_PROPERTY(bool iniDirty READ iniDirty NOTIFY iniChanged)
    Q_PROPERTY(bool iniLoading READ iniLoading NOTIFY iniChanged)
    Q_PROPERTY(QString iniError READ iniError NOTIFY iniChanged)
    Q_PROPERTY(QString logPath READ logPath NOTIFY logChanged)
    Q_PROPERTY(QString logText READ logText NOTIFY logChanged)
    Q_PROPERTY(bool logTruncated READ logTruncated NOTIFY logChanged)
    Q_PROPERTY(bool logLoading READ logLoading NOTIFY logChanged)
    Q_PROPERTY(QString logError READ logError NOTIFY logChanged)

  public:
    explicit ModFileController(QObject* parent = nullptr);

    QString iniPath() const;
    QString iniText() const;
    QVariantList iniSections() const;
    bool iniDirty() const;
    bool iniLoading() const;
    QString iniError() const;
    QString logPath() const;
    QString logText() const;
    bool logTruncated() const;
    bool logLoading() const;
    QString logError() const;

    Q_INVOKABLE void loadIni(const QString& gamePath, const QString& relativePath);
    Q_INVOKABLE void setIniText(const QString& text);
    Q_INVOKABLE void setIniValue(int lineIndex, const QString& value);
    Q_INVOKABLE bool saveIni();
    Q_INVOKABLE void revertIni();
    Q_INVOKABLE void reloadIni();
    Q_INVOKABLE void loadLog(const QString& gamePath, const QString& relativePath);
    Q_INVOKABLE bool openLogExternally() const;

  signals:
    void iniChanged();
    void logChanged();

  private:
    void loadIniInternal(const QString& gamePath, const QString& relativePath, bool force);
    void rebuildSections();

    QString m_iniPath;
    QString m_iniGamePath;
    QString m_iniAbsolutePath;
    QString m_iniText;
    QString m_iniOriginalText;
    QByteArray m_iniOriginalBytes;
    QVariantList m_iniSections;
    quint64 m_iniRequestId = 0;
    bool m_iniLoading = false;
    QString m_iniError;
    QString m_logPath;
    QString m_logAbsolutePath;
    QString m_logText;
    QString m_logError;
    quint64 m_logRequestId = 0;
    bool m_logTruncated = false;
    bool m_logLoading = false;
};
