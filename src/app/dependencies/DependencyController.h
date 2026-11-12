#pragma once

#include <QFutureWatcher>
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
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)

  public:
    explicit DependencyController(QString settingsFilePath, QObject* parent = nullptr);

    QVariantMap scanResult() const;
    QString gamePath() const;
    void setGamePath(const QString& path);
    QString error() const;
    bool scanning() const;

    Q_INVOKABLE QVariantMap savedScan(const QString& path) const;
    Q_INVOKABLE QVariantMap scan(const QString& path);
    Q_INVOKABLE void scanAsync(const QString& path);

  signals:
    void scanResultChanged();
    void gamePathChanged();
    void errorChanged();
    void scanningChanged();

  private:
    void setError(const QString& error);
    void setScanning(bool scanning);

    QString m_gamePath;
    QString m_scanPath;
    QString m_error;
    DependencyScanResult m_scanResult;
    DependencyScanStore m_store;
    bool m_scanning = false;
    QFutureWatcher<QPair<DependencyScanResult, QString>> m_scanWatcher;
};
