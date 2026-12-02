#include "DependencyInstaller.h"

#include "ArchiveExtractor.h"
#include "FileTransaction.h"
#include "PackageLayout.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>
#include <QVersionNumber>
#include <QtConcurrentRun>

namespace {
DependencyKind dependencyKind(int value) {
    switch (value) {
    case 0:
        return DependencyKind::OptiScaler;
    case 1:
        return DependencyKind::ScriptHook;
    default:
        return DependencyKind::LennyModLoader;
    }
}

QString dependencyName(DependencyKind kind) {
    switch (kind) {
    case DependencyKind::OptiScaler:
        return "OptiScaler";
    case DependencyKind::ScriptHook:
        return "ScriptHook V2";
    case DependencyKind::LennyModLoader:
        return "Lenny's Mod Loader";
    }
    return {};
}

QVersionNumber releaseVersionNumber(QString version) {
    version = version.trimmed();
    if (version.startsWith(QLatin1Char('v'), Qt::CaseInsensitive))
        version.remove(0, 1);
    return QVersionNumber::fromString(version);
}
} // namespace

DependencyInstaller::DependencyInstaller(QObject* parent) : QObject(parent) {
    connect(&m_releaseDownloader, &OptiScalerReleaseDownloader::archiveReady, this,
            [this](const QString& path, const QString& version) {
                finishOperation();
                emit archiveDownloaded(path, version);
            });
    connect(&m_releaseDownloader, &OptiScalerReleaseDownloader::failed, this,
            [this](const QString& message) {
                if (m_checkingOptiScalerUpdate) {
                    m_checkingOptiScalerUpdate = false;
                    m_updateCheckError = message;
                    emit updateStateChanged();
                    return;
                }
                finishOperation();
                setError(message);
                emit installFailed(message);
            });
    connect(&m_releaseDownloader, &OptiScalerReleaseDownloader::latestVersionFound, this,
            [this](const QString& version) {
                m_latestOptiScalerVersion = version;
                m_checkingOptiScalerUpdate = false;
                m_updateCheckError.clear();
                const QVersionNumber installed = releaseVersionNumber(m_installedOptiScalerVersion);
                const QVersionNumber latest = releaseVersionNumber(m_latestOptiScalerVersion);
                m_optiScalerUpdateAvailable = !installed.isNull() && !latest.isNull() &&
                                              QVersionNumber::compare(latest, installed) > 0;
                emit updateStateChanged();
            });
    connect(&m_releaseDownloader, &OptiScalerReleaseDownloader::progress, this,
            &DependencyInstaller::downloadProgress);
    connect(&m_installWatcher, &QFutureWatcher<InstallResult>::finished, this, [this] {
        const InstallResult result = m_installWatcher.result();
        const QString tool = dependencyName(dependencyKind(m_activeTool));
        if (result.success && m_activeTool == 0 && !m_settingsFilePath.isEmpty()) {
            QSettings settings(m_settingsFilePath, QSettings::IniFormat);
            settings.setValue("Dependencies/gamePath", QDir::cleanPath(QDir::fromNativeSeparators(
                                                           m_operationGamePath.trimmed())));
            if (m_operationReleaseVersion.isEmpty())
                settings.remove("Dependencies/optiscalerVersion");
            else
                settings.setValue("Dependencies/optiscalerVersion", m_operationReleaseVersion);
            settings.sync();
        }
        finishOperation();
        setError(result.error);
        if (result.success)
            emit installCompleted(tool, result.backupPath);
        else
            emit installFailed(result.error);
    });
}

DependencyInstaller::~DependencyInstaller() { m_installWatcher.waitForFinished(); }
bool DependencyInstaller::busy() const { return m_busy; }
bool DependencyInstaller::downloading() const { return m_downloading; }
int DependencyInstaller::activeTool() const { return m_activeTool; }
QString DependencyInstaller::operationGamePath() const { return m_operationGamePath; }
QString DependencyInstaller::optiScalerUpdateStatus() const {
    if (m_checkingOptiScalerUpdate)
        return QStringLiteral("Checking for OptiScaler updates…");
    if (!m_updateCheckError.isEmpty())
        return m_updateCheckError;
    if (m_latestOptiScalerVersion.isEmpty())
        return {};
    if (m_installedOptiScalerVersion.isEmpty())
        return QStringLiteral("Installed version unknown · latest %1")
            .arg(m_latestOptiScalerVersion);
    if (m_optiScalerUpdateAvailable)
        return QStringLiteral("Update available: %1 · installed %2")
            .arg(m_latestOptiScalerVersion, m_installedOptiScalerVersion);
    return QStringLiteral("Up to date · %1").arg(m_installedOptiScalerVersion);
}
QString DependencyInstaller::optiScalerLatestVersion() const { return m_latestOptiScalerVersion; }
bool DependencyInstaller::optiScalerUpdateAvailable() const { return m_optiScalerUpdateAvailable; }
bool DependencyInstaller::checkingOptiScalerUpdate() const { return m_checkingOptiScalerUpdate; }
void DependencyInstaller::setSettingsFilePath(const QString& path) { m_settingsFilePath = path; }

void DependencyInstaller::finishOperation() {
    m_busy = false;
    m_downloading = false;
    m_activeTool = -1;
    emit stateChanged();
}

QString DependencyInstaller::error() const { return m_error; }

void DependencyInstaller::setError(const QString& message) {
    if (m_error == message)
        return;
    m_error = message;
    emit errorChanged();
}

void DependencyInstaller::downloadOptiScaler() {
    if (m_busy)
        return;
    setError({});
    m_busy = true;
    m_downloading = true;
    m_activeTool = 0;
    emit stateChanged();
    m_releaseDownloader.start();
}

void DependencyInstaller::checkOptiScalerUpdate(const QString& installedVersion) {
    const QString normalizedInstalledVersion = installedVersion.trimmed();
    if (m_busy ||
        (m_checkingOptiScalerUpdate && m_installedOptiScalerVersion == normalizedInstalledVersion))
        return;
    m_installedOptiScalerVersion = normalizedInstalledVersion;
    m_latestOptiScalerVersion.clear();
    m_updateCheckError.clear();
    m_optiScalerUpdateAvailable = false;
    m_checkingOptiScalerUpdate = true;
    emit updateStateChanged();
    m_releaseDownloader.checkLatest();
}

void DependencyInstaller::installArchive(
    int tool, const QString& archivePath, const QString& gamePath,
    const QString& graphicsApi, // NOLINT(bugprone-easily-swappable-parameters)
    const QString& releaseVersion) {
    if (m_busy)
        return;
    if (tool < 0 || tool > 2 || (graphicsApi != "Vulkan" && graphicsApi != "DirectX")) {
        setError("Unknown dependency or graphics API selection.");
        emit installFailed(m_error);
        return;
    }
    setError({});
    m_busy = true;
    m_activeTool = tool;
    m_operationGamePath = gamePath;
    m_operationReleaseVersion = releaseVersion.trimmed();
    const QString backupRoot =
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/backups/" +
        QUuid::createUuid().toString(QUuid::WithoutBraces);
    emit stateChanged();
    const InstallRequest request{dependencyKind(tool),
                                 archivePath,
                                 gamePath,
                                 graphicsApi == "DirectX" ? GraphicsApi::DirectX
                                                          : GraphicsApi::Vulkan,
                                 backupRoot,
                                 m_operationReleaseVersion};
    m_installWatcher.setFuture(QtConcurrent::run([request] { return performInstall(request); }));
}

DependencyInstaller::InstallResult
DependencyInstaller::performInstall(const InstallRequest& request) {
    const auto fail = [](const QString& message) { return InstallResult{false, message, {}}; };
    const QFileInfo source(request.archivePath);
    const QDir gameDirectory(request.gamePath);
    if (!source.isFile() || !gameDirectory.exists())
        return fail("Choose a downloaded archive and a valid RDR 2 game folder.");
    if (!QFileInfo(gameDirectory.absoluteFilePath("RDR2.exe")).isFile())
        return fail("The selected folder does not contain RDR2.exe.");

    QTemporaryDir staging;
    if (!staging.isValid())
        return fail("Satchel could not create a temporary extraction folder.");
    QStringList extractedFiles;
    QString operationError;
    if (!ArchiveExtractor::extract(request.archivePath, QDir(staging.path()), extractedFiles,
                                   operationError))
        return fail(operationError);

    const InstallPlan plan = PackageLayout::createPlan(request.kind, extractedFiles, staging.path(),
                                                       request.graphicsApi, operationError);
    if (plan.isEmpty())
        return fail(operationError);

    const auto result = FileTransaction::apply(gameDirectory, plan, request.backupRoot);
    return {result.success, result.error, result.backupPath};
}
