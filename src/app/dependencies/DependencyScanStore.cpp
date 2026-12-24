#include "DependencyScanStore.h"

#include <QDir>
#include <QSettings>

namespace {
QString normalizedPath(const QString& path) {
    return QDir::cleanPath(QDir::fromNativeSeparators(path.trimmed()));
}
} // namespace

DependencyScanStore::DependencyScanStore(QString settingsFilePath)
    : m_settingsFilePath(std::move(settingsFilePath)) {}

QVariantMap DependencyScanStore::load(const QString& gamePath) const {
    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    if (settings.value("Dependencies/gamePath").toString() != normalizedPath(gamePath))
        return {};

    QVariantMap result;
    const QStringList keys{"scannedAt",
                           "optiscaler",
                           "optiscalerEvidence",
                           "lml",
                           "lmlEvidence",
                           "scripthook",
                           "scripthookEvidence",
                           "dinput8Loader",
                           "dinput8LoaderEvidence",
                           "optiscalerVersion"};
    for (const QString& key : keys) {
        const QVariant value = settings.value("Dependencies/" + key);
        if (value.isValid())
            result.insert(key, value);
    }
    return result;
}

bool DependencyScanStore::save(const QString& gamePath, const QVariantMap& scan,
                               QString* error) const {
    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    settings.setValue("Dependencies/gamePath", normalizedPath(gamePath));
    for (auto it = scan.cbegin(); it != scan.cend(); ++it)
        settings.setValue("Dependencies/" + it.key(), it.value());
    settings.sync();
    if (settings.status() == QSettings::NoError)
        return true;
    if (error)
        *error = QStringLiteral("Could not save dependency scan to %1").arg(m_settingsFilePath);
    return false;
}
