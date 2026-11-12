#include "GameSetup.h"

#include <QCoreApplication>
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
    QSettings steamRegistry(QStringLiteral("HKEY_CURRENT_USER\\Software\\Valve\\Steam"),
                            QSettings::NativeFormat);
    const QString steamPath = steamRegistry.value("SteamPath").toString();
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
    const QString libraryFile = QDir(steamRoot).filePath("steamapps/libraryfolders.vdf");
    QFile file(libraryFile);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return libraries;

    const QString contents = QString::fromUtf8(file.readAll());
    const QRegularExpression pathExpression(QStringLiteral("\"path\"\\s+\"([^\"]+)\""));
    auto matches = pathExpression.globalMatch(contents);
    while (matches.hasNext()) {
        QString path = matches.next().captured(1);
        path.replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
        libraries << QDir::cleanPath(path);
    }
    libraries.removeDuplicates();
    return libraries;
}

QStringList candidateGamePaths() {
    QStringList candidates;
    const QString gameDirectory = QStringLiteral("steamapps/common/Red Dead Redemption 2");
    for (const QString& steamRoot : steamRoots()) {
        for (const QString& library : librariesForSteamRoot(steamRoot))
            candidates << QDir(library).filePath(gameDirectory);
    }
#ifdef Q_OS_WIN
    const QString programFilesX86 = qEnvironmentVariable("ProgramFiles(x86)");
    if (!programFilesX86.isEmpty())
        candidates
            << QDir(programFilesX86).filePath("Steam/steamapps/common/Red Dead Redemption 2");
#endif
    candidates.removeDuplicates();
    return candidates;
}
} // namespace

GameSetup::GameSetup(QObject* parent)
    : QObject(parent),
      m_settingsFilePath(QDir(QCoreApplication::applicationDirPath()).filePath("satchel.ini")) {}

QString GameSetup::settingsFilePath() const { return m_settingsFilePath; }

QString GameSetup::savedGamePath() const {
    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    return settings.value("Game/path").toString();
}

QString GameSetup::detectGamePath() const {
    for (const QString& candidate : candidateGamePaths()) {
        if (validateGamePath(candidate).isEmpty())
            return QDir::cleanPath(candidate);
    }
    return {};
}

QString GameSetup::validateGamePath(const QString& path) const {
    const QString localPath = QDir::fromNativeSeparators(path.trimmed());
    const QFileInfo directoryInfo(localPath);
    if (localPath.isEmpty() || !directoryInfo.exists() || !directoryInfo.isDir())
        return QStringLiteral(
            "That folder could not be found. Check the path or choose the game folder.");

    const QDir directory(localPath);
    const QStringList entries = directory.entryList(QDir::Files | QDir::NoDotAndDotDot);
    for (const QString& entry : entries) {
        if (entry.compare(QStringLiteral("RDR2.exe"), Qt::CaseInsensitive) == 0 ||
            entry.compare(QStringLiteral("PlayRDR2.exe"), Qt::CaseInsensitive) == 0)
            return {};
    }
    return QStringLiteral("This folder does not contain RDR2.exe or PlayRDR2.exe. Choose the Red "
                          "Dead Redemption 2 install folder.");
}

bool GameSetup::saveGamePath(const QString& path) {
    const QString error = validateGamePath(path);
    if (!error.isEmpty()) {
        m_lastError = error;
        return false;
    }

    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    settings.setValue("Game/path", QDir::cleanPath(QDir::fromNativeSeparators(path.trimmed())));
    settings.setValue("Game/setupComplete", true);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        m_lastError =
            QStringLiteral("Satchel could not write its settings file beside the application: %1")
                .arg(m_settingsFilePath);
        return false;
    }
    m_lastError.clear();
    return true;
}

QString GameSetup::lastError() const { return m_lastError; }
