#pragma once

#include <QString>

class AppSettings final {
  public:
    // Canonical settings location inside the user's configuration folder.
    // A legacy satchel.ini beside the executable is copied there on first use.
    static QString defaultFilePath();

    explicit AppSettings(QString filePath);

    QString filePath() const;
    QString gamePath() const;
    bool saveGamePath(const QString& path, QString* error = nullptr) const;

  private:
    QString m_filePath;
};
