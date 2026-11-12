#include "AppSettings.h"

#include <QDir>
#include <QSettings>

AppSettings::AppSettings(QString filePath) : m_filePath(std::move(filePath)) {}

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
