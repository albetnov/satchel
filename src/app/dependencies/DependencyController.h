#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QVariantMap>

#include "DependencyScanResult.h"
#include "DependencyScanStore.h"

class AppDatabase;

class DependencyController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap scanResult READ scanResult NOTIFY scanResultChanged)
    Q_PROPERTY(QString gamePath READ gamePath WRITE setGamePath NOTIFY gamePathChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(
        bool dinput8LoaderPresent READ dinput8LoaderPresent NOTIFY dinput8LoaderPresentChanged)

  public:
    explicit DependencyController(AppDatabase& database, QObject* parent = nullptr);

    QVariantMap scanResult() const;
    QString gamePath() const;
    void setGamePath(const QString& path);
    QString error() const;
    bool scanning() const;
    bool dinput8LoaderPresent() const;

    Q_INVOKABLE QVariantMap savedScan(const QString& path) const;
    Q_INVOKABLE QVariantMap scan(const QString& path);
    Q_INVOKABLE void scanAsync(const QString& path);
    Q_INVOKABLE void refreshDinput8Loader();

  signals:
    void scanResultChanged();
    void gamePathChanged();
    void errorChanged();
    void scanningChanged();
    void dinput8LoaderPresentChanged();

  private:
    void setError(const QString& error);
    void setScanning(bool scanning);

    QString m_gamePath;
    QString m_scanPath;
    QString m_error;
    DependencyScanResult m_scanResult;
    DependencyScanStore m_store;
    bool m_scanning = false;
    bool m_dinput8LoaderPresent = false;
    QFutureWatcher<QPair<DependencyScanResult, QString>> m_scanWatcher;
};
