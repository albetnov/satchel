#pragma once

#include <QString>

class AppSettings final {
  public:
    explicit AppSettings(QString filePath);

    QString filePath() const;
    QString gamePath() const;
    bool saveGamePath(const QString& path, QString* error = nullptr) const;

  private:
    QString m_filePath;
};
