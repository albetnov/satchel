#include "AppSettings.h"

#include "../storage/SecretStore.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

AppSettings::AppSettings(QString filePath, SecretStore* secretStore)
    : m_filePath(std::move(filePath)), m_secretStore(secretStore) {}

SecretStore& AppSettings::secretStore() const {
    return m_secretStore ? *m_secretStore : defaultSecretStore();
}

namespace {
QString configDirectory() {
    // The AppImage mount (and any read-only install location) cannot hold
    // settings, so canonical files live in the user configuration folder.
    const QString configDir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (!configDir.isEmpty())
        QDir().mkpath(configDir);
    return configDir;
}
} // namespace

QString AppSettings::defaultFilePath() {
    QString legacyPath =
        QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("satchel.ini"));
    const QString configDir = configDirectory();
    if (configDir.isEmpty())
        return legacyPath;

    const QString path = QDir(configDir).filePath(QStringLiteral("satchel.ini"));
    if (path != legacyPath && !QFileInfo::exists(path) && QFileInfo::exists(legacyPath))
        QFile::copy(legacyPath, path);
    return path;
}

QString AppSettings::defaultDatabaseFilePath() {
    const QString configDir = configDirectory();
    if (configDir.isEmpty())
        return QDir(QCoreApplication::applicationDirPath())
            .filePath(QStringLiteral("satchel.sqlite"));
    return QDir(configDir).filePath(QStringLiteral("satchel.sqlite"));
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

QString AppSettings::nexusApiKey(QString* error) const {
    return secretStore().read(SecretKeys::nexusApiKey(), error).trimmed();
}

bool AppSettings::saveNexusApiKey(const QString& key, QString* error) const {
    const QString trimmed = key.trimmed();
    if (trimmed.isEmpty())
        return secretStore().remove(SecretKeys::nexusApiKey(), error);
    return secretStore().write(SecretKeys::nexusApiKey(), trimmed, error);
}

bool AppSettings::clearNexusApiKey(QString* error) const {
    return secretStore().remove(SecretKeys::nexusApiKey(), error);
}
