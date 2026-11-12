#include "GameLocator.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QStringList>

namespace {
QStringList steamRoots() {
    QStringList roots;
#ifdef Q_OS_WIN
    const QString programFilesX86 = qEnvironmentVariable("ProgramFiles(x86)");
    const QString programFiles = qEnvironmentVariable("ProgramFiles");
    const QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
    if (!programFilesX86.isEmpty())
        roots << QDir(programFilesX86).filePath("Steam");
    if (!programFiles.isEmpty())
        roots << QDir(programFiles).filePath("Steam");
    if (!localAppData.isEmpty())
        roots << QDir(localAppData).filePath("Steam");
    QSettings registry(QStringLiteral("HKEY_CURRENT_USER\\Software\\Valve\\Steam"),
                       QSettings::NativeFormat);
    const QString steamPath = registry.value("SteamPath").toString();
    if (!steamPath.isEmpty())
        roots << QDir::fromNativeSeparators(steamPath);
#else
    const QString home = QDir::homePath();
    roots << QDir(home).filePath(".steam/steam") << QDir(home).filePath(".steam/root")
          << QDir(home).filePath(".local/share/Steam")
          << QDir(home).filePath(".var/app/com.valvesoftware.Steam/.local/share/Steam");
    const QString steamEnv = qEnvironmentVariable("STEAM_COMPAT_CLIENT_INSTALL_PATH");
    if (!steamEnv.isEmpty())
        roots << steamEnv;
#endif
    roots.removeDuplicates();
    return roots;
}

QStringList librariesForSteamRoot(const QString& steamRoot) {
    QStringList libraries{steamRoot};
    QFile file(QDir(steamRoot).filePath("steamapps/libraryfolders.vdf"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return libraries;
    const QString contents = QString::fromUtf8(file.readAll());
    const QRegularExpression expression(QStringLiteral("\\\"path\\\"\\s+\\\"([^\\\"]+)\\\""));
    auto matches = expression.globalMatch(contents);
    while (matches.hasNext()) {
        QString path = matches.next().captured(1);
        path.replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
        libraries << QDir::cleanPath(path);
    }
    libraries.removeDuplicates();
    return libraries;
}
} // namespace

QString GameLocator::detectGamePath() {
    for (const QString& root : steamRoots()) {
        for (const QString& library : librariesForSteamRoot(root)) {
            const QString candidate =
                QDir(library).filePath("steamapps/common/Red Dead Redemption 2");
            if (validateGamePath(candidate).isEmpty())
                return QDir::cleanPath(candidate);
        }
    }
#ifdef Q_OS_WIN
    const QString programFilesX86 = qEnvironmentVariable("ProgramFiles(x86)");
    if (!programFilesX86.isEmpty()) {
        const QString candidate =
            QDir(programFilesX86).filePath("Steam/steamapps/common/Red Dead Redemption 2");
        if (validateGamePath(candidate).isEmpty())
            return QDir::cleanPath(candidate);
    }
#endif
    return {};
}

QString GameLocator::validateGamePath(const QString& path) {
    const QString localPath = QDir::fromNativeSeparators(path.trimmed());
    const QFileInfo info(localPath);
    if (localPath.isEmpty() || !info.exists() || !info.isDir())
        return QStringLiteral(
            "That folder could not be found. Check the path or choose the game folder.");
    const QStringList entries = QDir(localPath).entryList(QDir::Files | QDir::NoDotAndDotDot);
    for (const QString& entry : entries) {
        if (entry.compare(QStringLiteral("RDR2.exe"), Qt::CaseInsensitive) == 0 ||
            entry.compare(QStringLiteral("PlayRDR2.exe"), Qt::CaseInsensitive) == 0)
            return {};
    }
    return QStringLiteral("This folder does not contain RDR2.exe or PlayRDR2.exe. Choose the Red "
                          "Dead Redemption 2 install folder.");
}
