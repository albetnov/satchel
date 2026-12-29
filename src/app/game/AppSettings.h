#pragma once

#include <QString>

class SecretStore;

class AppSettings final {
  public:
    // Canonical settings location inside the user's configuration folder.
    // A legacy satchel.ini beside the executable is copied there on first use.
    static QString defaultFilePath();

    // Canonical SQLite data-store location beside the settings file.
    static QString defaultDatabaseFilePath();

    explicit AppSettings(QString filePath, SecretStore* secretStore = nullptr);

    QString filePath() const;
    QString gamePath() const;
    bool saveGamePath(const QString& path, QString* error = nullptr) const;
    QString nexusApiKey(QString* error = nullptr) const;
    bool saveNexusApiKey(const QString& key, QString* error = nullptr) const;
    bool clearNexusApiKey(QString* error = nullptr) const;

  private:
    SecretStore& secretStore() const;

    QString m_filePath;
    SecretStore* m_secretStore = nullptr;
};
