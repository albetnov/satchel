#pragma once

#include <QObject>
#include <QString>
#include <QUrl>

class GameSetup final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString settingsFilePath READ settingsFilePath CONSTANT)

  public:
    explicit GameSetup(QObject* parent = nullptr);

    QString settingsFilePath() const;

    Q_INVOKABLE QString savedGamePath() const;
    Q_INVOKABLE QString detectGamePath() const;
    Q_INVOKABLE QString validateGamePath(const QString& path) const;
    Q_INVOKABLE bool saveGamePath(const QString& path);
    Q_INVOKABLE QString lastError() const;
    Q_INVOKABLE QString localFilePath(const QUrl& url) const;

  private:
    QString m_settingsFilePath;
    QString m_lastError;
};
