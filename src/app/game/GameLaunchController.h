#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

class GameLaunchController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool active READ active NOTIFY stateChanged)
    Q_PROPERTY(bool running READ running NOTIFY stateChanged)
    Q_PROPERTY(QString protonLogPath READ protonLogPath NOTIFY stateChanged)
    Q_PROPERTY(bool crashDetected READ crashDetected NOTIFY crashDetectedChanged)
    Q_PROPERTY(QString crashSummary READ crashSummary NOTIFY crashDetectedChanged)
    Q_PROPERTY(QString crashLogExcerpt READ crashLogExcerpt NOTIFY crashDetectedChanged)
    Q_PROPERTY(QString crashLogSource READ crashLogSource NOTIFY crashDetectedChanged)
    Q_PROPERTY(QStringList crashFilePaths READ crashFilePaths NOTIFY crashDetectedChanged)
    Q_PROPERTY(
        QStringList protonCrashFilePaths READ protonCrashFilePaths NOTIFY crashDetectedChanged)
    Q_PROPERTY(bool umuAvailable READ umuAvailable NOTIFY umuChanged)
    Q_PROPERTY(QString umuPath READ umuPath NOTIFY umuChanged)
    Q_PROPERTY(bool nonSteamConfigured READ nonSteamConfigured NOTIFY launchConfigurationChanged)
    Q_PROPERTY(bool usesNonSteamLaunch READ usesNonSteamLaunch NOTIFY launchConfigurationChanged)

  public:
    explicit GameLaunchController(QObject* parent = nullptr);
    ~GameLaunchController() override;

    QString state() const;
    bool active() const;
    bool running() const;
    QString protonLogPath() const;
    bool crashDetected() const;
    QString crashSummary() const;
    QString crashLogExcerpt() const;
    QString crashLogSource() const;
    QStringList crashFilePaths() const;
    QStringList protonCrashFilePaths() const;
    bool umuAvailable() const;
    QString umuPath() const;
    bool nonSteamConfigured() const;
    bool usesNonSteamLaunch() const;

    void setSettingsFilePath(const QString& path);
    Q_INVOKABLE void setConfiguredGamePath(const QString& path);

    Q_INVOKABLE bool launch(const QString& gamePath);
    Q_INVOKABLE bool launchSelected(const QString& gamePath);
    Q_INVOKABLE void stopWatching();
    Q_INVOKABLE void detectUmu();
    Q_INVOKABLE QVariantMap nonSteamConfiguration(const QString& gamePath) const;
    Q_INVOKABLE bool saveNonSteamConfiguration(const QString& gamePath, const QString& executable,
                                               const QString& arguments,
                                               const QString& workingDirectory,
                                               const QString& protonPath,
                                               const QString& prefixPath);
    Q_INVOKABLE void useSteamLaunch();
    Q_INVOKABLE bool launchNonSteam(const QString& gamePath);

  signals:
    void stateChanged();
    void crashDetectedChanged();
    void umuChanged();
    void launchConfigurationChanged();

  private slots:
    void inspectSession();

  private:
    QSet<qint64> gameProcessIds() const;
    QHash<QString, QString> crashDumpSnapshot() const;
    QHash<QString, QString> directorySnapshot(const QString& path) const;
    void rememberProcessHandles(const QSet<qint64>& processIds);
    QString protonCrashReportDirectory(const QSet<qint64>& processIds) const;
    void finishSession(quint64 sessionGeneration);
    void inspectScriptHookLog();
    void prepareSession(const QString& gamePath);
    QString settingsGroupForGame(const QString& gamePath) const;

    QString m_state;
    QString m_gamePath;
    QString m_protonLogPath;
    QDateTime m_startedAt;
    QDateTime m_logModifiedAtStart;
    QHash<QString, QString> m_crashDumpsAtStart;
    QHash<qint64, quintptr> m_processHandles;
    QSet<qint64> m_baselineProcessIds;
    QSet<qint64> m_sessionProcessIds;
    QTimer m_pollTimer;
    QString m_crashSummary;
    QString m_crashLogExcerpt;
    QString m_crashLogSource;
    QString m_scriptHookLogPath;
    QString m_scriptHookExceptionType;
    QString m_scriptHookModuleName;
    QByteArray m_scriptHookPendingLine;
    QStringList m_scriptHookTailLines;
    QSet<QString> m_scriptHookIncidentKeys;
    qint64 m_scriptHookLogOffset = 0;
    QStringList m_crashFilePaths;
    QString m_windowsExceptionCode;
    QString m_protonCrashReportDir;
    QStringList m_protonCrashFilePaths;
    QHash<QString, QString> m_protonCrashFilesAtStart;
    bool m_crashReportBaselineCaptured = false;
    bool m_scriptHookErrorDetected = false;
    quint64 m_sessionGeneration = 0;
    bool m_crashDetected = false;
    bool m_active = false;
    bool m_running = false;
    QString m_settingsFilePath;
    QString m_configuredGamePath;
    QString m_umuPath;
    bool m_nonSteamConfigured = false;
    bool m_usesNonSteamLaunch = false;
    bool m_sessionUsesUmu = false;
};
