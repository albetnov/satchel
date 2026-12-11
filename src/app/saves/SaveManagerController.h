#pragma once

#include <QObject>
#include <QVariantList>

class SaveManagerController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY profilesChanged)
    Q_PROPERTY(QVariantList saves READ saves NOTIFY savesChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)

  public:
    explicit SaveManagerController(QString settingsFilePath, QObject* parent = nullptr);
    QVariantList profiles() const;
    QVariantList saves() const;
    QString error() const;
    Q_INVOKABLE void scan(const QString& gamePath);
    Q_INVOKABLE bool useProfile(const QString& path);
    Q_INVOKABLE bool installSave(const QString& sourcePath, const QString& slot);
    Q_INVOKABLE bool backupPromptEnabled() const;
    Q_INVOKABLE void setBackupPromptEnabled(bool enabled);
  signals:
    void profilesChanged();
    void savesChanged();
    void stateChanged();

  private:
    QString m_settingsPath;
    QString m_profilePath;
    QString m_error;
    QVariantList m_profiles;
    QVariantList m_saves;
    void scanProfile(const QString& path);
};
