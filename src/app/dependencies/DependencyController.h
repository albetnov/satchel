#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>

#include "DependencyScanResult.h"
#include "DependencyScanStore.h"

class DependencyController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap scanResult READ scanResult NOTIFY scanResultChanged)
    Q_PROPERTY(QString gamePath READ gamePath WRITE setGamePath NOTIFY gamePathChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

  public:
    explicit DependencyController(QString settingsFilePath, QObject* parent = nullptr);

    QVariantMap scanResult() const;
    QString gamePath() const;
    void setGamePath(const QString& path);
    QString error() const;

    Q_INVOKABLE QVariantMap savedScan(const QString& path) const;
    Q_INVOKABLE QVariantMap scan(const QString& path);

  signals:
    void scanResultChanged();
    void gamePathChanged();
    void errorChanged();

  private:
    void setError(const QString& error);

    QString m_gamePath;
    QString m_error;
    DependencyScanResult m_scanResult;
    DependencyScanStore m_store;
};
