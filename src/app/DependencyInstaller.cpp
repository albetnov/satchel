#include "DependencyInstaller.h"

#include "dependencies/ArchiveExtractor.h"
#include "dependencies/FileTransaction.h"
#include "dependencies/PackageLayout.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTemporaryDir>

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
            &DependencyInstaller::archiveDownloaded);
    connect(&m_releaseDownloader, &OptiScalerReleaseDownloader::failed, this,
            [this](const QString& message) {
                setError(message);
                emit installFailed(message);
            });
    connect(&m_releaseDownloader, &OptiScalerReleaseDownloader::progress, this,
            &DependencyInstaller::downloadProgress);
}

QString DependencyInstaller::error() const { return m_error; }

void DependencyInstaller::setError(const QString& message) {
    if (m_error == message)
        return;
    m_error = message;
    emit errorChanged();
}

void DependencyInstaller::downloadOptiScaler() {
    setError({});
    m_releaseDownloader.start();
}

bool DependencyInstaller::installArchive(int tool, const QString& archivePath,
                                         const QString& gamePath, const QString& graphicsApi) {
    const auto fail = [this](const QString& message) {
        setError(message);
        emit installFailed(message);
        return false;
    };
    if (tool < 0 || tool > 2)
        return fail("Unknown dependency selection.");

    const QFileInfo source(archivePath);
    const QDir gameDirectory(gamePath);
    if (!source.isFile() || !gameDirectory.exists())
        return fail("Choose a downloaded archive and a valid RDR 2 game folder.");
    if (!QFileInfo(gameDirectory.absoluteFilePath("RDR2.exe")).isFile())
        return fail("The selected folder does not contain RDR2.exe.");

    QTemporaryDir staging;
    if (!staging.isValid())
        return fail("Satchel could not create a temporary extraction folder.");
    QStringList extractedFiles;
    QString operationError;
    if (!ArchiveExtractor::extract(archivePath, staging.path(), extractedFiles, operationError))
        return fail(operationError);

    const DependencyKind kind = dependencyKind(tool);
    const InstallPlan plan = PackageLayout::createPlan(kind, extractedFiles, staging.path(),
                                                       graphicsApi, operationError);
    if (plan.isEmpty())
        return fail(operationError);

    const QString backupRoot =
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/backups/" +
        QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss-zzz");
    if (!FileTransaction::apply(gameDirectory, plan, backupRoot, operationError))
        return fail(operationError);

    setError({});
    emit installCompleted(dependencyName(kind), backupRoot);
    return true;
}
