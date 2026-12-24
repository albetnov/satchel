#include "DependencyInstaller.h"

#include "ArchiveExtractor.h"
#include "FileTransaction.h"
#include "PackageLayout.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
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
    case 3:
        return DependencyKind::UltimateAsiLoader;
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
    case DependencyKind::UltimateAsiLoader:
        return "Ultimate ASI Loader";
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
            [this](const QString& path, const QString& version, const QString& patcherPath) {
                finishOperation();
                emit archiveDownloaded(path, version, patcherPath);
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
    connect(&m_asiLoaderDownloader, &UltimateAsiLoaderDownloader::archiveReady, this,
            [this](const QString& path) {
                finishOperation();
                emit archiveDownloaded(path, {}, {});
            });
    connect(&m_asiLoaderDownloader, &UltimateAsiLoaderDownloader::failed, this,
            [this](const QString& message) {
                finishOperation();
                setError(message);
                emit installFailed(message);
            });
    connect(&m_asiLoaderDownloader, &UltimateAsiLoaderDownloader::progress, this,
            &DependencyInstaller::downloadProgress);
    connect(&m_asiLoaderDownloader, &UltimateAsiLoaderDownloader::stageChanged, this,
            [this](const QString& stage) {
                m_downloadStage = stage;
                emit downloadProgress(0, 0);
                emit stateChanged();
            });
    connect(&m_releaseDownloader, &OptiScalerReleaseDownloader::stageChanged, this,
            [this](const QString& stage) {
                m_downloadStage = stage;
                emit downloadProgress(0, 0);
                emit stateChanged();
            });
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
        setInstallNotice(result.success ? result.notice : QString{});
        if (result.success)
            emit installCompleted(tool, result.backupPath);
        else
            emit installFailed(result.error);
    });
}

DependencyInstaller::~DependencyInstaller() { m_installWatcher.waitForFinished(); }
bool DependencyInstaller::busy() const { return m_busy; }
bool DependencyInstaller::downloading() const { return m_downloading; }
QString DependencyInstaller::downloadStage() const { return m_downloadStage; }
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
    m_downloadStage.clear();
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

void DependencyInstaller::setInstallNotice(const QString& notice) {
    if (m_installNotice == notice)
        return;
    m_installNotice = notice;
    emit installNoticeChanged();
}

QString DependencyInstaller::installNotice() const { return m_installNotice; }

void DependencyInstaller::downloadOptiScaler(const QString& graphicsApi) {
    if (m_busy)
        return;
    setError({});
    setInstallNotice({});
    m_busy = true;
    m_downloading = true;
    m_downloadStage = "Checking the latest OptiScaler release";
    m_activeTool = 0;
    emit stateChanged();
    m_releaseDownloader.start(graphicsApi == "Vulkan");
}

void DependencyInstaller::downloadUltimateAsiLoader() {
    if (m_busy)
        return;
    setError({});
    setInstallNotice({});
    m_busy = true;
    m_downloading = true;
    m_downloadStage = "Downloading Ultimate ASI Loader";
    m_activeTool = 3;
    emit stateChanged();
    m_asiLoaderDownloader.start();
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
    const QString& releaseVersion, const QString& optiPatcherPath) {
    if (m_busy)
        return;
    if (tool < 0 || tool > 3 || (graphicsApi != "Vulkan" && graphicsApi != "DirectX")) {
        setError("Unknown dependency or graphics API selection.");
        emit installFailed(m_error);
        return;
    }
    setError({});
    setInstallNotice({});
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
                                 m_operationReleaseVersion,
                                 optiPatcherPath};
    m_installWatcher.setFuture(QtConcurrent::run([request] { return performInstall(request); }));
}

DependencyInstaller::InstallResult
DependencyInstaller::performInstall(const InstallRequest& request) {
    const auto fail = [](const QString& message) { return InstallResult{false, message, {}, {}}; };
    const QFileInfo source(request.archivePath);
    const QDir gameDirectory(request.gamePath);
    if (!source.isFile() || !gameDirectory.exists())
        return fail("Choose a downloaded archive and a valid RDR 2 game folder.");
    if (!QFileInfo(gameDirectory.absoluteFilePath("RDR2.exe")).isFile())
        return fail("The selected folder does not contain RDR2.exe.");
    if (request.kind == DependencyKind::OptiScaler && request.graphicsApi == GraphicsApi::Vulkan) {
        if (!QFileInfo(gameDirectory.filePath("dinput8.dll")).isFile())
            return fail("Vulkan OptiScaler needs an ASI loader at RDR2/dinput8.dll. Install "
                        "Ultimate ASI Loader or ScriptHook V2 first, then try again.");
        if (!QFileInfo(request.optiPatcherPath).isFile())
            return fail("Vulkan OptiScaler also needs OptiPatcher.asi. Fetch the latest package "
                        "again to download it.");
    }

    QTemporaryDir staging;
    if (!staging.isValid())
        return fail("Satchel could not create a temporary extraction folder.");
    if (request.kind == DependencyKind::OptiScaler && request.graphicsApi == GraphicsApi::Vulkan &&
        !QFile::copy(request.optiPatcherPath, staging.path() + "/OptiPatcher.asi"))
        return fail("Could not stage OptiPatcher.asi for installation.");
    QStringList extractedFiles;
    QString operationError;
    if (!ArchiveExtractor::extract(request.archivePath, QDir(staging.path()), extractedFiles,
                                   operationError))
        return fail(operationError);

    InstallPlan plan = PackageLayout::createPlan(request.kind, extractedFiles, staging.path(),
                                                 request.graphicsApi, operationError);
    if (plan.isEmpty())
        return fail(operationError);

    QString notice;
    const bool hasExistingLoader = QFileInfo(gameDirectory.filePath("dinput8.dll")).isFile();
    if (request.kind == DependencyKind::ScriptHook && hasExistingLoader) {
        InstallPlan preserved;
        for (const InstallFile& file : plan) {
            if (file.destinationPath.compare("dinput8.dll", Qt::CaseInsensitive) == 0) {
                notice = QStringLiteral("Existing dinput8.dll was kept; ScriptHook V2's bundled "
                                        "ASI loader was not installed.");
                continue;
            }
            preserved.append(file);
        }
        plan = preserved;
    } else if (request.kind == DependencyKind::UltimateAsiLoader && hasExistingLoader) {
        notice = QStringLiteral("Previous dinput8.dll was backed up and replaced; ScriptHook V2 "
                                "installs will keep this ASI loader.");
    }

    if (request.kind == DependencyKind::OptiScaler && request.graphicsApi == GraphicsApi::Vulkan) {
        const QString iniPath = QDir(staging.path()).filePath("OptiScaler.ini");
        if (!QFileInfo::exists(iniPath))
            return fail("The OptiScaler package is missing OptiScaler.ini.");
        QFile ini(iniPath);
        if (!ini.open(QIODevice::ReadOnly))
            return fail("Could not read OptiScaler.ini.");
        QByteArray iniContents = ini.readAll();
        ini.close();
        const QRegularExpression pluginSetting("^[ \\t]*LoadAsiPlugins[ \\t]*=.*$",
                                               QRegularExpression::CaseInsensitiveOption |
                                                   QRegularExpression::MultilineOption);
        QString iniText = QString::fromUtf8(iniContents);
        if (iniText.contains(pluginSetting)) {
            iniContents =
                iniText.replace(pluginSetting, QStringLiteral("LoadAsiPlugins=true")).toUtf8();
        } else {
            if (!iniContents.isEmpty() && !iniContents.endsWith('\n'))
                iniContents.append('\n');
            iniContents.append("LoadAsiPlugins=true\n");
        }
        QSaveFile iniOutput(iniPath);
        if (!iniOutput.open(QIODevice::WriteOnly) ||
            iniOutput.write(iniContents) != iniContents.size() || !iniOutput.commit())
            return fail("Could not enable ASI plugin loading in OptiScaler.ini.");
        for (InstallFile& file : plan) {
            if (file.destinationPath.compare("OptiScaler.ini", Qt::CaseInsensitive) == 0)
                file.sourcePath = iniPath;
        }
        if (QFileInfo(gameDirectory.filePath("OptiScaler.ini")).isFile() &&
            QFileInfo(gameDirectory.filePath("winmm.dll")).isFile())
            plan.append({{}, "winmm.dll", true});
    }

    const auto result = FileTransaction::apply(gameDirectory, plan, request.backupRoot);
    return {result.success, result.error, result.backupPath, notice};
}
