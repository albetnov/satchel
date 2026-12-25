#include "GameLaunchController.h"

#include "../diagnostics/ScriptHookTraceParser.h"
#include "GameLocator.h"

#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <utility>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
// clang-format off
// TlHelp32.h depends on types defined by Windows.h, so this order is required on MSVC.
#include <Windows.h>
#include <TlHelp32.h>
// clang-format on
#endif

GameLaunchController::GameLaunchController(QObject* parent) : QObject(parent) {
    m_pollTimer.setInterval(1000);
    connect(&m_pollTimer, &QTimer::timeout, this, &GameLaunchController::inspectSession);
    detectUmu();
}

GameLaunchController::~GameLaunchController() {
#ifdef Q_OS_WIN
    for (const quintptr rawHandle : m_processHandles)
        CloseHandle(reinterpret_cast<HANDLE>(rawHandle));
#endif
}

QString GameLaunchController::state() const { return m_state; }
bool GameLaunchController::active() const { return m_active; }
bool GameLaunchController::running() const { return m_running; }
QString GameLaunchController::protonLogPath() const { return m_protonLogPath; }
bool GameLaunchController::crashDetected() const { return m_crashDetected; }
QString GameLaunchController::crashSummary() const { return m_crashSummary; }
QString GameLaunchController::crashLogExcerpt() const { return m_crashLogExcerpt; }
QString GameLaunchController::crashLogSource() const { return m_crashLogSource; }
QStringList GameLaunchController::crashFilePaths() const { return m_crashFilePaths; }
QStringList GameLaunchController::protonCrashFilePaths() const { return m_protonCrashFilePaths; }
bool GameLaunchController::umuAvailable() const { return !m_umuPath.isEmpty(); }
QString GameLaunchController::umuPath() const { return m_umuPath; }
bool GameLaunchController::nonSteamConfigured() const { return m_nonSteamConfigured; }
bool GameLaunchController::usesNonSteamLaunch() const { return m_usesNonSteamLaunch; }

void GameLaunchController::setSettingsFilePath(const QString& path) { m_settingsFilePath = path; }

QString GameLaunchController::settingsGroupForGame(const QString& gamePath) const {
    const QString normalized = QDir::cleanPath(QDir::fromNativeSeparators(gamePath.trimmed()));
    const QByteArray hash =
        QCryptographicHash::hash(normalized.toUtf8(), QCryptographicHash::Sha256).toHex();
    return QStringLiteral("Run/nonSteam/") + QString::fromLatin1(hash);
}

void GameLaunchController::setConfiguredGamePath(const QString& path) {
    m_configuredGamePath = QDir::cleanPath(QDir::fromNativeSeparators(path.trimmed()));
    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    settings.beginGroup(settingsGroupForGame(m_configuredGamePath));
    m_nonSteamConfigured = settings.value(QStringLiteral("configured"), false).toBool();
    m_usesNonSteamLaunch =
        m_nonSteamConfigured && settings.value(QStringLiteral("use"), false).toBool();
    emit launchConfigurationChanged();
}

QVariantMap GameLaunchController::nonSteamConfiguration(const QString& gamePath) const {
    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    settings.beginGroup(settingsGroupForGame(gamePath));
    return {
        {QStringLiteral("executable"), settings.value(QStringLiteral("executable")).toString()},
        {QStringLiteral("arguments"), settings.value(QStringLiteral("arguments")).toString()},
        {QStringLiteral("workingDirectory"),
         settings.value(QStringLiteral("workingDirectory")).toString()},
        {QStringLiteral("protonPath"), settings.value(QStringLiteral("protonPath")).toString()},
        {QStringLiteral("prefixPath"), settings.value(QStringLiteral("prefixPath")).toString()}};
}

bool GameLaunchController::saveNonSteamConfiguration(
    const QString& gamePath, // NOLINT(bugprone-easily-swappable-parameters)
    const QString& executable, const QString& arguments, const QString& workingDirectory,
    const QString& protonPath, const QString& prefixPath) {
    const QFileInfo executableInfo(executable.trimmed());
    if (!executableInfo.isFile() ||
        executableInfo.suffix().compare(QStringLiteral("exe"), Qt::CaseInsensitive) != 0) {
        m_state = QStringLiteral("Choose an existing .exe file to launch.");
        emit stateChanged();
        return false;
    }
    const QString chosenWorkingDirectory = workingDirectory.trimmed().isEmpty()
                                               ? QString()
                                               : QDir::cleanPath(workingDirectory.trimmed());
    if (!chosenWorkingDirectory.isEmpty() && !QFileInfo(chosenWorkingDirectory).isDir()) {
        m_state =
            QStringLiteral("The working folder could not be found. Choose an existing folder.");
        emit stateChanged();
        return false;
    }
#ifdef Q_OS_LINUX
    detectUmu();
    if (!umuAvailable()) {
        m_state = QStringLiteral("UMU Launcher was not found. Install UMU, then check again.");
        emit stateChanged();
        return false;
    }
#endif
    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    settings.beginGroup(settingsGroupForGame(gamePath));
    settings.setValue(QStringLiteral("configured"), true);
    settings.setValue(QStringLiteral("use"), true);
    settings.setValue(QStringLiteral("executable"), executableInfo.absoluteFilePath());
    settings.setValue(QStringLiteral("arguments"), arguments.trimmed());
    settings.setValue(QStringLiteral("workingDirectory"), chosenWorkingDirectory);
    settings.setValue(QStringLiteral("protonPath"), protonPath.trimmed());
    settings.setValue(QStringLiteral("prefixPath"), prefixPath.trimmed());
    settings.endGroup();
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        m_state = QStringLiteral("Satchel could not save the non-Steam launch settings.");
        emit stateChanged();
        return false;
    }
    setConfiguredGamePath(gamePath);
    m_state.clear();
    emit stateChanged();
    return true;
}

void GameLaunchController::useSteamLaunch() {
    if (m_configuredGamePath.isEmpty())
        return;
    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    settings.setValue(settingsGroupForGame(m_configuredGamePath) + QStringLiteral("/use"), false);
    settings.sync();
    setConfiguredGamePath(m_configuredGamePath);
}

void GameLaunchController::detectUmu() {
#ifdef Q_OS_LINUX
    QString found = QStandardPaths::findExecutable(QStringLiteral("umu-run"));
    if (found.isEmpty()) {
        const QString userInstall = QDir::home().filePath(QStringLiteral(".local/bin/umu-run"));
        if (QFileInfo(userInstall).isExecutable())
            found = userInstall;
    }
    if (found != m_umuPath) {
        m_umuPath = std::move(found);
        emit umuChanged();
    }
#else
    if (!m_umuPath.isEmpty()) {
        m_umuPath.clear();
        emit umuChanged();
    }
#endif
}

bool GameLaunchController::launch(const QString& gamePath) {
    if (m_active) {
        m_state = QStringLiteral("Satchel is already watching an RDR 2 session.");
        emit stateChanged();
        return false;
    }
    const QString validationError = GameLocator::validateGamePath(gamePath);
    if (!validationError.isEmpty()) {
        m_state = validationError;
        emit stateChanged();
        return false;
    }

    prepareSession(gamePath);
    m_sessionUsesUmu = false;
    if (!QDesktopServices::openUrl(QUrl(QStringLiteral("steam://run/1174180")))) {
#ifdef Q_OS_WIN
        for (const quintptr rawHandle : m_processHandles)
            CloseHandle(reinterpret_cast<HANDLE>(rawHandle));
#endif
        m_processHandles.clear();
        m_state = QStringLiteral("Could not open Steam. Check that Steam is installed.");
        emit stateChanged();
        return false;
    }

    m_active = true;
    m_running = !m_baselineProcessIds.isEmpty();
    if (m_running) {
        m_sessionProcessIds = m_baselineProcessIds;
        m_state = QStringLiteral("RDR 2 was already running · Satchel is watching this session");
    } else {
        m_state = QStringLiteral("Steam launch requested · waiting for RDR 2");
    }
    m_pollTimer.start();
    emit stateChanged();
    return true;
}

bool GameLaunchController::launchSelected(const QString& gamePath) {
    if (m_usesNonSteamLaunch)
        return launchNonSteam(gamePath);
    return launch(gamePath);
}

bool GameLaunchController::launchNonSteam(const QString& gamePath) {
    if (m_active) {
        m_state = QStringLiteral("Satchel is already watching an RDR 2 session.");
        emit stateChanged();
        return false;
    }
    const QString validationError = GameLocator::validateGamePath(gamePath);
    if (!validationError.isEmpty()) {
        m_state = validationError;
        emit stateChanged();
        return false;
    }
    const QVariantMap configuration = nonSteamConfiguration(gamePath);
    const QString executable = configuration.value(QStringLiteral("executable")).toString();
    const QFileInfo executableInfo(executable);
    if (!m_nonSteamConfigured || !executableInfo.isFile()) {
        m_state = QStringLiteral("Set up a non-Steam executable before launching.");
        emit stateChanged();
        return false;
    }
#ifdef Q_OS_LINUX
    detectUmu();
    if (!umuAvailable()) {
        m_state = QStringLiteral("UMU Launcher was not found. Install UMU, then check again.");
        emit stateChanged();
        return false;
    }
#endif
    prepareSession(gamePath);
    QProcess process;
    const QString configuredWorkingDirectory =
        configuration.value(QStringLiteral("workingDirectory")).toString();
    process.setWorkingDirectory(configuredWorkingDirectory.isEmpty() ? executableInfo.absolutePath()
                                                                     : configuredWorkingDirectory);
    const QStringList launchArguments =
        QProcess::splitCommand(configuration.value(QStringLiteral("arguments")).toString());
#ifdef Q_OS_WIN
    process.setProgram(executableInfo.absoluteFilePath());
    process.setArguments(launchArguments);
    m_sessionUsesUmu = false;
    const QString launchMethod = QStringLiteral("Windows process");
#elif defined(Q_OS_LINUX)
    process.setProgram(m_umuPath);
    process.setArguments(QStringList{executableInfo.absoluteFilePath()} + launchArguments);
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    const QString protonPath = configuration.value(QStringLiteral("protonPath")).toString();
    const QString prefixPath = configuration.value(QStringLiteral("prefixPath")).toString();
    if (!protonPath.isEmpty())
        environment.insert(QStringLiteral("PROTONPATH"), protonPath);
    if (!prefixPath.isEmpty()) {
        environment.insert(QStringLiteral("WINEPREFIX"), prefixPath);
    } else {
        const QString hash = settingsGroupForGame(gamePath).section(QLatin1Char('/'), -1);
        const QString defaultPrefix =
            QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
                .filePath(QStringLiteral("proton-prefixes/rdr2-") + hash);
        QDir().mkpath(QFileInfo(defaultPrefix).absolutePath());
        environment.insert(QStringLiteral("WINEPREFIX"), defaultPrefix);
    }
    process.setProcessEnvironment(environment);
    m_sessionUsesUmu = true;
    const QString launchMethod = QStringLiteral("UMU / Proton");
#else
    m_state = QStringLiteral("Non-Steam executable launching is not supported on this platform.");
    emit stateChanged();
    return false;
#endif
    if (!process.startDetached()) {
        m_state = QStringLiteral("Satchel could not start the configured non-Steam launcher.");
        emit stateChanged();
        return false;
    }
    m_active = true;
    m_running = !m_baselineProcessIds.isEmpty();
    if (m_running) {
        m_sessionProcessIds = m_baselineProcessIds;
        m_state = QStringLiteral("RDR 2 was already running · Satchel is watching this session");
    } else {
        m_state = launchMethod + QStringLiteral(" launch requested · waiting for RDR 2");
    }
    m_pollTimer.start();
    emit stateChanged();
    return true;
}

void GameLaunchController::prepareSession(const QString& gamePath) {
    m_gamePath = QDir::cleanPath(QDir::fromNativeSeparators(gamePath.trimmed()));
    m_baselineProcessIds = gameProcessIds();
    m_sessionProcessIds.clear();
    m_startedAt = QDateTime::currentDateTimeUtc();
    m_protonLogPath.clear();
    m_crashDumpsAtStart = crashDumpSnapshot();
    m_crashDetected = false;
    m_scriptHookErrorDetected = false;
    m_crashSummary.clear();
    m_crashLogExcerpt.clear();
    m_crashLogSource.clear();
    m_scriptHookLogPath = QDir(m_gamePath).filePath(QStringLiteral("ScriptHookRDR2.log"));
    m_scriptHookExceptionType.clear();
    m_scriptHookModuleName.clear();
    m_scriptHookLogOffset = QFileInfo(m_scriptHookLogPath).size();
    m_scriptHookPendingLine.clear();
    m_scriptHookTailLines.clear();
    m_scriptHookIncidentKeys.clear();
    m_crashFilePaths.clear();
    m_protonCrashFilePaths.clear();
    m_protonCrashReportDir.clear();
    m_protonCrashFilesAtStart.clear();
    m_crashReportBaselineCaptured = false;
    m_windowsExceptionCode.clear();
    rememberProcessHandles(m_baselineProcessIds);
    ++m_sessionGeneration;
    emit crashDetectedChanged();
#ifdef Q_OS_LINUX
    const QString logPath = QDir::home().filePath(QStringLiteral("steam-1174180.log"));
    const QFileInfo logInfo(logPath);
    m_logModifiedAtStart = logInfo.lastModified().toUTC();
#endif
}

void GameLaunchController::stopWatching() {
    if (!m_active || m_running)
        return;
    m_active = false;
    m_pollTimer.stop();
    m_state = QStringLiteral("Satchel stopped waiting · Steam may still be starting RDR 2");
    emit stateChanged();
}

void GameLaunchController::inspectSession() {
    const QSet<qint64> current = gameProcessIds();
    if (!m_running) {
        for (const qint64 pid : current) {
            if (!m_baselineProcessIds.contains(pid))
                m_sessionProcessIds.insert(pid);
        }
        if (!m_sessionProcessIds.isEmpty()) {
            rememberProcessHandles(m_sessionProcessIds);
#ifdef Q_OS_LINUX
            m_protonCrashReportDir = protonCrashReportDirectory(m_sessionProcessIds);
            if (!m_protonCrashReportDir.isEmpty()) {
                m_protonCrashFilesAtStart = directorySnapshot(m_protonCrashReportDir);
                m_crashReportBaselineCaptured = true;
            }
#endif
            m_running = true;
            m_state = QStringLiteral("RDR 2 is running · Satchel is watching this session");
            emit stateChanged();
            return;
        }
        if (m_startedAt.msecsTo(QDateTime::currentDateTimeUtc()) > 120000 &&
            !m_state.startsWith(QStringLiteral("Still waiting"))) {
            m_state =
                QStringLiteral("Still waiting for RDR 2 · slow Proton startup can take a while");
            emit stateChanged();
        }
        return;
    }

    inspectScriptHookLog();
    rememberProcessHandles(current);
#ifdef Q_OS_LINUX
    if (m_protonCrashReportDir.isEmpty())
        m_protonCrashReportDir = protonCrashReportDirectory(m_sessionProcessIds);
    if (!m_protonCrashReportDir.isEmpty() && !m_crashReportBaselineCaptured) {
        m_protonCrashFilesAtStart = directorySnapshot(m_protonCrashReportDir);
        m_crashReportBaselineCaptured = true;
    }
#endif
    for (auto it = m_sessionProcessIds.begin(); it != m_sessionProcessIds.end();) {
        if (!current.contains(*it))
#ifdef Q_OS_WIN
        {
            const auto handleIt = m_processHandles.find(*it);
            if (handleIt != m_processHandles.end()) {
                HANDLE process = reinterpret_cast<HANDLE>(handleIt.value());
                DWORD exitCode = STILL_ACTIVE;
                if (WaitForSingleObject(process, 0) == WAIT_OBJECT_0 &&
                    GetExitCodeProcess(process, &exitCode) && exitCode >= 0xC0000000UL) {
                    m_windowsExceptionCode =
                        QStringLiteral("0x%1").arg(exitCode, 8, 16, QLatin1Char('0')).toUpper();
                }
                CloseHandle(process);
                m_processHandles.erase(handleIt);
            }
            it = m_sessionProcessIds.erase(it);
        }
#else
            it = m_sessionProcessIds.erase(it);
#endif
        else
            ++it;
    }
    if (!m_sessionProcessIds.isEmpty())
        return;

    m_running = false;
    m_pollTimer.stop();
    m_state = QStringLiteral("RDR 2 closed · checking for crash evidence");
    emit stateChanged();
    const quint64 sessionGeneration = m_sessionGeneration;
    QTimer::singleShot(1800, this,
                       [this, sessionGeneration]() { finishSession(sessionGeneration); });
}

void GameLaunchController::finishSession(quint64 sessionGeneration) {
    if (sessionGeneration != m_sessionGeneration || !m_active)
        return;
    m_active = false;
#ifdef Q_OS_LINUX
    const QFileInfo logInfo(QDir::home().filePath(QStringLiteral("steam-1174180.log")));
    const QDateTime modifiedAtEnd = logInfo.lastModified().toUTC();
    if (!m_sessionUsesUmu && logInfo.isFile() && modifiedAtEnd > m_logModifiedAtStart &&
        modifiedAtEnd >= m_startedAt.addSecs(-1))
        m_protonLogPath = logInfo.absoluteFilePath();
    if (!m_protonLogPath.isEmpty()) {
        QFile log(m_protonLogPath);
        if (log.open(QIODevice::ReadOnly)) {
            const qint64 bytesToRead = 2LL * 1024 * 1024;
            if (log.size() > bytesToRead)
                log.seek(log.size() - bytesToRead);
            const QStringList lines = QString::fromUtf8(log.readAll()).split('\n');
            const QRegularExpression marker(
                QStringLiteral("unhandled exception|unhandled page fault|"
                               "exception_access_violation|segmentation fault"),
                QRegularExpression::CaseInsensitiveOption);
            QStringList evidenceLines;
            for (qsizetype index = 0; index < lines.size(); ++index) {
                if (!marker.match(lines.at(index)).hasMatch())
                    continue;
                const qsizetype first = qMax<qsizetype>(0, index - 1);
                const qsizetype last = qMin<qsizetype>(lines.size() - 1, index + 1);
                for (qsizetype excerptIndex = first; excerptIndex <= last; ++excerptIndex) {
                    const QString line = lines.at(excerptIndex).trimmed();
                    if (!line.isEmpty() && !evidenceLines.contains(line))
                        evidenceLines.append(line);
                }
            }
            while (evidenceLines.size() > 18)
                evidenceLines.removeLast();
            if (!m_scriptHookErrorDetected) {
                m_crashLogExcerpt = evidenceLines.join('\n').left(5000);
                m_crashLogSource = QStringLiteral("Proton log");
            }
        }
    }
#endif
    if (!m_protonCrashReportDir.isEmpty()) {
        const QHash<QString, QString> currentReports = directorySnapshot(m_protonCrashReportDir);
        for (auto it = currentReports.cbegin(); it != currentReports.cend(); ++it) {
            const QFileInfo info(it.key());
            if (!m_protonCrashFilesAtStart.contains(it.key()) ||
                m_protonCrashFilesAtStart.value(it.key()) != it.value()) {
                if (info.lastModified().toUTC() >= m_startedAt.addSecs(-1))
                    m_protonCrashFilePaths.append(it.key());
            }
        }
    }
    const QHash<QString, QString> currentDumps = crashDumpSnapshot();
    for (auto it = currentDumps.cbegin(); it != currentDumps.cend(); ++it) {
        if (!m_crashDumpsAtStart.contains(it.key()) ||
            m_crashDumpsAtStart.value(it.key()) != it.value())
            m_crashFilePaths.append(it.key());
    }
    const bool hasDump = !m_crashFilePaths.isEmpty();
    const bool hasProtonArtifact = !m_protonCrashFilePaths.isEmpty();
    const bool hasLogSignal = !m_crashLogExcerpt.isEmpty();
    const bool hasWindowsException = !m_windowsExceptionCode.isEmpty();
    m_crashDetected = hasDump || hasProtonArtifact || hasLogSignal || hasWindowsException ||
                      m_scriptHookErrorDetected;
    if (hasWindowsException) {
        m_crashSummary =
            QStringLiteral("Windows reported an exception exit code (%1) for the game process.")
                .arg(m_windowsExceptionCode);
        if (hasDump)
            m_crashSummary += QStringLiteral(
                " A new crash dump was also found; Satchel has not decoded its stack trace.");
    } else if (hasProtonArtifact) {
        m_crashSummary = QStringLiteral(
            "Proton wrote new crash-report files during this game session. The report may include "
            "logs or a dump; Satchel does not decode dump traces.");
    } else if (hasDump) {
        m_crashSummary = QStringLiteral(
            "A new Windows crash dump was found. Satchel has not decoded its stack trace.");
    } else if (m_scriptHookErrorDetected) {
        const QString mod =
            m_scriptHookModuleName.isEmpty() ? QStringLiteral("a mod") : m_scriptHookModuleName;
        m_crashSummary = QStringLiteral("ScriptHook logged %1 in %2 before RDR 2 exited.")
                             .arg(m_scriptHookExceptionType, mod);
    } else if (hasLogSignal) {
        m_crashSummary =
            QStringLiteral("The Proton log contains a possible unhandled-exception signal. It may "
                           "refer to a helper process and does not establish the cause.");
    }
    m_state = m_crashDetected ? QStringLiteral("RDR 2 closed · crash evidence found")
              : m_protonLogPath.isEmpty()
                  ? QStringLiteral("RDR 2 closed · no crash evidence found")
                  : QStringLiteral("RDR 2 closed · Proton log available; no crash signal found");
    emit stateChanged();
    emit crashDetectedChanged();
}

void GameLaunchController::inspectScriptHookLog() {
    const QFileInfo info(m_scriptHookLogPath);
    if (!info.isFile() || info.isSymLink())
        return;
    if (info.size() < m_scriptHookLogOffset) {
        m_scriptHookLogOffset = 0;
        m_scriptHookPendingLine.clear();
        m_scriptHookTailLines.clear();
    }
    QFile log(m_scriptHookLogPath);
    if (!log.open(QIODevice::ReadOnly) || !log.seek(m_scriptHookLogOffset))
        return;
    constexpr qint64 maxReadPerPoll = 512LL * 1024;
    const QByteArray appended = log.read(maxReadPerPoll);
    m_scriptHookLogOffset += appended.size();
    if (appended.isEmpty())
        return;
    m_scriptHookPendingLine.append(appended);
    qsizetype newline = -1;
    while ((newline = m_scriptHookPendingLine.indexOf('\n')) >= 0) {
        const QByteArray bytes = m_scriptHookPendingLine.left(newline);
        m_scriptHookPendingLine.remove(0, newline + 1);
        const QString line = QString::fromUtf8(bytes).trimmed();
        if (line.isEmpty())
            continue;
        m_scriptHookTailLines.append(line);
        while (m_scriptHookTailLines.size() > 80)
            m_scriptHookTailLines.removeFirst();
    }
    constexpr qsizetype maxPendingLineBytes = 32LL * 1024;
    if (m_scriptHookPendingLine.size() > maxPendingLineBytes)
        m_scriptHookPendingLine = m_scriptHookPendingLine.right(maxPendingLineBytes);

    const auto incidents = diagnostics::parseScriptHookIncidents(m_scriptHookTailLines);
    for (const auto& incident : incidents) {
        const QString key = incident.moduleName + QLatin1Char('|') + incident.exceptionType +
                            QLatin1Char('|') + incident.excerpt;
        if (m_scriptHookIncidentKeys.contains(key))
            continue;
        m_scriptHookIncidentKeys.insert(key);
        m_scriptHookErrorDetected = true;
        m_scriptHookExceptionType = incident.exceptionType;
        m_scriptHookModuleName = incident.moduleName;
        m_crashDetected = true;
        const QString mod =
            incident.moduleName.isEmpty() ? QStringLiteral("a mod") : incident.moduleName;
        m_crashSummary = QStringLiteral("ScriptHook logged %1 in %2. RDR 2 is still running.")
                             .arg(incident.exceptionType, mod);
        m_crashLogExcerpt = incident.excerpt;
        m_crashLogSource = QStringLiteral("ScriptHookRDR2.log");
        m_state = QStringLiteral("RDR 2 is running · ScriptHook logged a mod error");
        emit stateChanged();
        emit crashDetectedChanged();
        break;
    }
}

QHash<QString, QString> GameLaunchController::crashDumpSnapshot() const {
    QHash<QString, QString> snapshot;
#ifdef Q_OS_WIN
    QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
    if (localAppData.isEmpty())
        localAppData = QDir::home().filePath(QStringLiteral("AppData/Local"));
    const QDir directory(QDir(localAppData).filePath(QStringLiteral("CrashDumps")));
    const QFileInfoList files = directory.entryInfoList(QStringList{QStringLiteral("*.dmp")},
                                                        QDir::Files | QDir::NoSymLinks);
    for (const QFileInfo& info : files) {
        const QString name = info.fileName();
        if (!name.startsWith(QStringLiteral("RDR2.exe."), Qt::CaseInsensitive) &&
            !name.startsWith(QStringLiteral("PlayRDR2.exe."), Qt::CaseInsensitive))
            continue;
        snapshot.insert(info.absoluteFilePath(),
                        QString::number(info.lastModified().toMSecsSinceEpoch()) + ':' +
                            QString::number(info.size()));
    }
#endif
    return snapshot;
}

QHash<QString, QString> GameLaunchController::directorySnapshot(const QString& path) const {
    QHash<QString, QString> snapshot;
    const QFileInfo directoryInfo(path);
    if (!directoryInfo.isDir() || directoryInfo.isSymLink())
        return snapshot;
    const QFileInfoList files =
        QDir(path).entryInfoList(QDir::Files | QDir::NoSymLinks, QDir::Name);
    for (const QFileInfo& info : files) {
        snapshot.insert(info.absoluteFilePath(),
                        QString::number(info.lastModified().toMSecsSinceEpoch()) + ':' +
                            QString::number(info.size()));
    }
    return snapshot;
}

QString GameLaunchController::protonCrashReportDirectory(const QSet<qint64>& processIds) const {
#ifdef Q_OS_LINUX
    for (const qint64 processId : processIds) {
        QFile environment(QStringLiteral("/proc/%1/environ").arg(processId));
        if (!environment.open(QIODevice::ReadOnly))
            continue;
        const QList<QByteArray> entries = environment.readAll().split('\0');
        for (const QByteArray& entry : entries) {
            constexpr char variable[] = "PROTON_CRASH_REPORT_DIR=";
            if (!entry.startsWith(variable))
                continue;
            const QString path = QString::fromLocal8Bit(entry.mid(sizeof(variable) - 1)).trimmed();
            const QFileInfo info(path);
            if (info.isDir() && !info.isSymLink())
                return info.absoluteFilePath();
        }
    }
#else
    Q_UNUSED(processIds);
#endif
    return {};
}

void GameLaunchController::rememberProcessHandles(const QSet<qint64>& processIds) {
#ifdef Q_OS_WIN
    for (const qint64 processId : processIds) {
        if (m_processHandles.contains(processId))
            continue;
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE,
                                     static_cast<DWORD>(processId));
        if (process)
            m_processHandles.insert(processId, reinterpret_cast<quintptr>(process));
    }
#else
    Q_UNUSED(processIds);
#endif
}

QSet<qint64> GameLaunchController::gameProcessIds() const {
    QSet<qint64> pids;
#ifdef Q_OS_WIN
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return pids;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (Process32FirstW(snapshot, &entry)) {
        do {
            const QString executable = QString::fromWCharArray(entry.szExeFile);
            if (executable.compare(QStringLiteral("RDR2.exe"), Qt::CaseInsensitive) == 0 ||
                executable.compare(QStringLiteral("PlayRDR2.exe"), Qt::CaseInsensitive) == 0)
                pids.insert(static_cast<qint64>(entry.th32ProcessID));
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
#else
    QDir proc(QStringLiteral("/proc"));
    const QStringList entries = proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& entry : entries) {
        bool ok = false;
        const qint64 pid = entry.toLongLong(&ok);
        if (!ok)
            continue;
        QFile commandLine(proc.filePath(entry + QStringLiteral("/cmdline")));
        if (!commandLine.open(QIODevice::ReadOnly))
            continue;
        const QByteArray command = commandLine.readAll().toLower();
        if (command.contains("rdr2.exe") || command.contains("playrdr2.exe"))
            pids.insert(pid);
    }
#endif
    return pids;
}
