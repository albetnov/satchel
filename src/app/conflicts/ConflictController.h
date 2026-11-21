#pragma once

#include "ConflictScanTypes.h"

#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QVariantMap>

#include <functional>

class ConflictController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString gamePath READ gamePath WRITE setGamePath NOTIFY gamePathChanged)
    Q_PROPERTY(QVariantMap result READ result NOTIFY resultChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(bool hasResult READ hasResult NOTIFY resultChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

  public:
    using ScanFunction = std::function<conflicts::ScanResult(const QString&)>;

    explicit ConflictController(QObject* parent = nullptr);
    explicit ConflictController(ScanFunction scanFunction, QObject* parent = nullptr);
    ~ConflictController() override;

    QString gamePath() const;
    void setGamePath(const QString& path);
    QVariantMap result() const;
    bool scanning() const;
    bool hasResult() const;
    QString error() const;

    Q_INVOKABLE void scanAsync();

  signals:
    void gamePathChanged();
    void resultChanged();
    void scanningChanged();
    void errorChanged();

  private:
    struct ScanOutcome {
        conflicts::ScanResult scanResult;
        QString error;
        QString path;
        quint64 generation = 0;
    };

    static QVariantMap toVariantMap(const conflicts::ScanResult& scanResult);
    void setError(const QString& error);
    void setScanning(bool scanning);

    QString m_gamePath;
    QString m_error;
    QVariantMap m_result;
    ScanFunction m_scanFunction;
    bool m_scanning = false;
    quint64 m_generation = 0;
    QFutureWatcher<ScanOutcome> m_scanWatcher;
};
