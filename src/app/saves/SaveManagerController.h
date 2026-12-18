#pragma once

#include <QObject>
#include <QTemporaryDir>
#include <QVariantList>
#include <QVariantMap>
#include <memory>

class SaveManagerController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY profilesChanged)
    Q_PROPERTY(QVariantList saves READ saves NOTIFY savesChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(bool pendingImportActive READ pendingImportActive NOTIFY pendingImportChanged)
    Q_PROPERTY(QString pendingSourceName READ pendingSourceName NOTIFY pendingImportChanged)
    Q_PROPERTY(QString pendingSourceOrigin READ pendingSourceOrigin NOTIFY pendingImportChanged)
    Q_PROPERTY(QString pendingError READ pendingError NOTIFY pendingImportChanged)
    Q_PROPERTY(QVariantList pendingCandidates READ pendingCandidates NOTIFY pendingImportChanged)
    Q_PROPERTY(QVariantMap pendingMetadata READ pendingMetadata NOTIFY pendingImportChanged)

  public:
    explicit SaveManagerController(QString settingsFilePath, QObject* parent = nullptr);
    ~SaveManagerController() override;
    QVariantList profiles() const;
    QVariantList saves() const;
    QString error() const;
    bool pendingImportActive() const;
    QString pendingSourceName() const;
    QString pendingSourceOrigin() const;
    QString pendingError() const;
    QVariantList pendingCandidates() const;
    QVariantMap pendingMetadata() const;
    Q_INVOKABLE void scan(const QString& gamePath);
    Q_INVOKABLE bool useProfile(const QString& path);
    Q_INVOKABLE bool installSave(const QString& sourcePath, const QString& slot);
    Q_INVOKABLE bool stageImport(const QString& sourcePath, const QVariantMap& metadata = {});
    Q_INVOKABLE void clearPendingImport();

  signals:
    void profilesChanged();
    void savesChanged();
    void stateChanged();
    void pendingImportChanged();

  private:
    QString m_settingsPath;
    QString m_profilePath;
    QString m_error;
    QVariantList m_profiles;
    QVariantList m_saves;
    bool m_pendingActive = false;
    QString m_pendingSourceName;
    QString m_pendingSourceOrigin;
    QString m_pendingError;
    QVariantList m_pendingCandidates;
    QVariantMap m_pendingMetadata;
    std::unique_ptr<QTemporaryDir> m_pendingStage;
    void scanProfile(const QString& path);
    void resetPendingState();
};
