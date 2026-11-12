#include "DependencyInstaller.h"

#include "ArchiveExtractor.h"
#include "FileTransaction.h"
#include "PackageLayout.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>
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
} // namespace

DependencyInstaller::DependencyInstaller(QObject* parent) : QObject(parent) {
    connect(&m_releaseDownloader, &OptiScalerReleaseDownloader::archiveReady, this,
            [this](const QString& path) {
                finishOperation();
                emit archiveDownloaded(path);
            });
    connect(&m_releaseDownloader, &OptiScalerReleaseDownloader::failed, this,
            [this](const QString& message) {
                finishOperation();
                setError(message);
                emit installFailed(message);
            });
    connect(&m_releaseDownloader, &OptiScalerReleaseDownloader::progress, this,
            &DependencyInstaller::downloadProgress);
    connect(&m_installWatcher, &QFutureWatcher<InstallResult>::finished, this, [this] {
        const InstallResult result = m_installWatcher.result();
        const QString tool = dependencyName(dependencyKind(m_activeTool));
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

void DependencyInstaller::installArchive(int tool, const QString& archivePath,
                                         const QString& gamePath, const QString& graphicsApi) {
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
    const QString backupRoot =
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/backups/" +
        QUuid::createUuid().toString(QUuid::WithoutBraces);
    emit stateChanged();
    const InstallRequest request{
        dependencyKind(tool), archivePath, gamePath,
        graphicsApi == "DirectX" ? GraphicsApi::DirectX : GraphicsApi::Vulkan, backupRoot};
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
