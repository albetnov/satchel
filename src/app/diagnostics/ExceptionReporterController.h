#pragma once

#include "DiagnosticTypes.h"

#include <QFutureWatcher>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

#include <functional>

namespace diagnostics {

class ExceptionReporterController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString gamePath READ gamePath WRITE setGamePath NOTIFY gamePathChanged)
    Q_PROPERTY(QStringList lmlLogPaths READ lmlLogPaths WRITE setLmlLogPaths NOTIFY inputsChanged)
    Q_PROPERTY(
        QStringList protonLogPaths READ protonLogPaths WRITE setProtonLogPaths NOTIFY inputsChanged)
    Q_PROPERTY(QStringList protonCrashFilePaths READ protonCrashFilePaths WRITE
                   setProtonCrashFilePaths NOTIFY inputsChanged)
    Q_PROPERTY(
        QStringList crashFilePaths READ crashFilePaths WRITE setCrashFilePaths NOTIFY inputsChanged)
    Q_PROPERTY(QString protonLogDir READ protonLogDir WRITE setProtonLogDir NOTIFY inputsChanged)
    Q_PROPERTY(
        QString protonCrashDir READ protonCrashDir WRITE setProtonCrashDir NOTIFY inputsChanged)
    Q_PROPERTY(bool collecting READ collecting NOTIFY collectingChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QVariantMap result READ result NOTIFY resultChanged)
    Q_PROPERTY(bool hasResult READ hasResult NOTIFY resultChanged)

  public:
    using CollectFunction = std::function<diagnostics::Session(const diagnostics::Context&)>;
    explicit ExceptionReporterController(QObject* parent = nullptr);
    explicit ExceptionReporterController(CollectFunction collectFunction,
                                         QObject* parent = nullptr);
    ~ExceptionReporterController() override;

    QString gamePath() const;
    void setGamePath(const QString& path);
    QStringList lmlLogPaths() const;
    void setLmlLogPaths(const QStringList& paths);
    QStringList protonLogPaths() const;
    void setProtonLogPaths(const QStringList& paths);
    QStringList protonCrashFilePaths() const;
    void setProtonCrashFilePaths(const QStringList& paths);
    QStringList crashFilePaths() const;
    void setCrashFilePaths(const QStringList& paths);
    QString protonLogDir() const;
    void setProtonLogDir(const QString& path);
    QString protonCrashDir() const;
    void setProtonCrashDir(const QString& path);
    bool collecting() const;
    QString status() const;
    QString error() const;
    QVariantMap result() const;
    bool hasResult() const;

    Q_INVOKABLE void collectAsync();
    Q_INVOKABLE bool exportJson(const QString& selectedPath);

  signals:
    void gamePathChanged();
    void inputsChanged();
    void collectingChanged();
    void statusChanged();
    void errorChanged();
    void resultChanged();
    void exportFinished(bool success, const QString& path, const QString& error);

  private:
    struct Outcome {
        diagnostics::Session session;
        QString error;
        QString gamePath;
        quint64 generation = 0;
    };

    void setCollecting(bool value);
    void setStatus(const QString& value);
    void setError(const QString& value);
    static QString localPath(const QString& path);

    QString m_gamePath;
    QStringList m_lmlLogPaths;
    QStringList m_protonLogPaths;
    QStringList m_protonCrashFilePaths;
    QStringList m_crashFilePaths;
    QString m_protonLogDir;
    QString m_protonCrashDir;
    QString m_status;
    QString m_error;
    QVariantMap m_result;
    QByteArray m_reportJson;
    bool m_collecting = false;
    quint64 m_generation = 0;
    QFutureWatcher<Outcome> m_watcher;
    CollectFunction m_collectFunction;
};

} // namespace diagnostics
