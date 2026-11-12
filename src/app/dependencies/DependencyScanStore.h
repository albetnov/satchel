#pragma once

#include <QString>
#include <QVariantMap>

class DependencyScanStore final {
  public:
    explicit DependencyScanStore(QString settingsFilePath);

    QVariantMap load(const QString& gamePath) const;
    bool save(const QString& gamePath, const QVariantMap& scan, QString* error = nullptr) const;

  private:
    QString m_settingsFilePath;
};
