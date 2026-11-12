#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class ModController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList mods READ mods NOTIFY scanResultChanged)
    Q_PROPERTY(QVariantList candidateFiles READ candidateFiles NOTIFY scanResultChanged)
    Q_PROPERTY(QString scannedAt READ scannedAt NOTIFY scanResultChanged)
    Q_PROPERTY(QString gamePath READ gamePath WRITE setGamePath NOTIFY gamePathChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)

  public:
    explicit ModController(QString settingsFilePath, QObject* parent = nullptr);

    QVariantList mods() const;
    QVariantList candidateFiles() const;
    QString scannedAt() const;
    QString gamePath() const;
    void setGamePath(const QString& path);
    QString error() const;
    bool scanning() const;

    Q_INVOKABLE bool hasSavedScan(const QString& path) const;
    Q_INVOKABLE void scanAsync(const QString& path);
    Q_INVOKABLE bool setModEnabled(const QString& modKey, bool enabled);
    Q_INVOKABLE bool associateFile(const QString& modKey, const QString& kind,
                                   const QString& relativePath);
    Q_INVOKABLE void clearAssociation(const QString& modKey, const QString& kind);

  signals:
    void scanResultChanged();
    void gamePathChanged();
    void errorChanged();
    void scanningChanged();

  private:
    void setError(const QString& error);
    void setScanning(bool scanning);
    void applyOverrides();
    void saveCache();
    bool setLmlEnabled(const QString& relativePath, bool enabled);

    QString m_settingsFilePath;
    QString m_gamePath;
    QString m_error;
    QString m_scannedAt;
    QVariantList m_mods;
    QVariantList m_baseMods;
    QVariantList m_files;
    QVariantMap m_overrides;
    bool m_scanning = false;
    QFutureWatcher<QPair<QVariantMap, QString>> m_scanWatcher;
};
