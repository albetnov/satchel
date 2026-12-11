#include "GameSetup.h"

#include "AppSettings.h"
#include "GameLocator.h"

GameSetup::GameSetup(QObject* parent)
    : QObject(parent), m_settingsFilePath(AppSettings::defaultFilePath()) {}

QString GameSetup::settingsFilePath() const { return m_settingsFilePath; }

QString GameSetup::savedGamePath() const { return AppSettings(m_settingsFilePath).gamePath(); }

QString GameSetup::detectGamePath() const { return GameLocator::detectGamePath(); }

QString GameSetup::validateGamePath(const QString& path) const {
    return GameLocator::validateGamePath(path);
}

bool GameSetup::saveGamePath(const QString& path) {
    const QString validationError = validateGamePath(path);
    if (!validationError.isEmpty()) {
        m_lastError = validationError;
        return false;
    }
    if (!AppSettings(m_settingsFilePath).saveGamePath(path, &m_lastError))
        return false;
    m_lastError.clear();
    return true;
}

QString GameSetup::lastError() const { return m_lastError; }

QString GameSetup::localFilePath(const QUrl& url) const { return url.toLocalFile(); }
