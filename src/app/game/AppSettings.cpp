#include "AppSettings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

AppSettings::AppSettings(QString filePath) : m_filePath(std::move(filePath)) {}

QString AppSettings::defaultFilePath() {
    // The AppImage mount (and any read-only install location) cannot hold
    // settings, so the canonical file lives in the user configuration folder.
    const QString legacyPath =
        QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("satchel.ini"));
    const QString configDir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (configDir.isEmpty())
        return legacyPath;

    QDir().mkpath(configDir);
    const QString path = QDir(configDir).filePath(QStringLiteral("satchel.ini"));
    if (path != legacyPath && !QFileInfo::exists(path) && QFileInfo::exists(legacyPath))
        QFile::copy(legacyPath, path);
    return path;
}

QString AppSettings::filePath() const { return m_filePath; }

QString AppSettings::gamePath() const {
    QSettings settings(m_filePath, QSettings::IniFormat);
    return settings.value("Game/path").toString();
}

bool AppSettings::saveGamePath(const QString& path, QString* error) const {
    QSettings settings(m_filePath, QSettings::IniFormat);
    settings.setValue("Game/path", QDir::cleanPath(QDir::fromNativeSeparators(path.trimmed())));
    settings.setValue("Game/setupComplete", true);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        if (error)
            *error =
                QStringLiteral("Satchel could not write its settings file: %1").arg(m_filePath);
        return false;
    }
    return true;
}

QString AppSettings::nexusApiKey() const {
    QSettings settings(m_filePath, QSettings::IniFormat);
    return settings.value(QStringLiteral("Nexus/apiKey")).toString().trimmed();
}

bool AppSettings::saveNexusApiKey(const QString& key, QString* error) const {
    const QString trimmed = key.trimmed();
    QSettings settings(m_filePath, QSettings::IniFormat);
    if (trimmed.isEmpty())
        settings.remove(QStringLiteral("Nexus/apiKey"));
    else
        settings.setValue(QStringLiteral("Nexus/apiKey"), trimmed);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        if (error)
            *error =
                QStringLiteral("Satchel could not write its settings file: %1").arg(m_filePath);
        return false;
    }
    return true;
}

void AppSettings::clearNexusApiKey() const {
    QSettings settings(m_filePath, QSettings::IniFormat);
    settings.remove(QStringLiteral("Nexus/apiKey"));
    settings.sync();
}
