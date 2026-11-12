#include "ModController.h"

#include "../game/GameLocator.h"
#include "ModScanner.h"

#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QSettings>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>

namespace {
QString cleanPath(const QString& path) {
    return QDir::cleanPath(QDir::fromNativeSeparators(path.trimmed()));
}

QVariantMap readJsonMap(const QVariant& value) {
    const auto doc = QJsonDocument::fromJson(value.toString().toUtf8());
    return doc.object().toVariantMap();
}
} // namespace

ModController::ModController(QString settingsFilePath, QObject* parent)
    : QObject(parent), m_settingsFilePath(std::move(settingsFilePath)) {
    connect(&m_scanWatcher, &QFutureWatcher<QPair<QVariantMap, QString>>::finished, this, [this]() {
        const auto [result, scanError] = m_scanWatcher.result();
        setError(scanError);
        if (scanError.isEmpty()) {
            m_scannedAt = result.value("scannedAt").toString();
            m_baseMods = result.value("mods").toList();
            m_mods = m_baseMods;
            m_files = result.value("files").toList();
            applyOverrides();
            saveCache();
            emit scanResultChanged();
        }
        setScanning(false);
    });
}

QVariantList ModController::mods() const { return m_mods; }
QVariantList ModController::candidateFiles() const { return m_files; }
QString ModController::scannedAt() const { return m_scannedAt; }
QString ModController::gamePath() const { return m_gamePath; }
QString ModController::error() const { return m_error; }
bool ModController::scanning() const { return m_scanning; }

void ModController::setGamePath(const QString& path) {
    const QString normalized = cleanPath(path);
    if (m_gamePath == normalized)
        return;
    m_gamePath = normalized;
    m_mods.clear();
    m_baseMods.clear();
    m_files.clear();
    m_scannedAt.clear();
    m_overrides.clear();
    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    const QString prefix = QStringLiteral("Mods/");
    if (settings.value(prefix + "gamePath").toString() == normalized) {
        const QVariantMap cache = readJsonMap(settings.value(prefix + "cache"));
        m_scannedAt = cache.value("scannedAt").toString();
        m_baseMods = cache.value("mods").toList();
        m_mods = m_baseMods;
        m_files = cache.value("files").toList();
        m_overrides = readJsonMap(settings.value(prefix + "overrides"));
        applyOverrides();
    }
    setError({});
    emit gamePathChanged();
    emit scanResultChanged();
}

bool ModController::hasSavedScan(const QString& path) const {
    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    const QVariantMap cache = readJsonMap(settings.value("Mods/cache"));
    return settings.value("Mods/gamePath").toString() == cleanPath(path) &&
           cache.contains("scannedAt") && cache.contains("mods") && cache.contains("files");
}

void ModController::scanAsync(const QString& path) {
    if (m_scanning)
        return;
    setGamePath(path);
    setScanning(true);
    m_scanWatcher.setFuture(QtConcurrent::run([path]() {
        const QString validationError = GameLocator::validateGamePath(path);
        if (!validationError.isEmpty())
            return qMakePair(QVariantMap{}, validationError);
        return qMakePair(ModScanner::scan(path), QString{});
    }));
}

bool ModController::associateFile(const QString& modKey, const QString& kind,
                                  const QString& relativePath) {
    if (kind != "ini" && kind != "log")
        return false;
    const bool fileExistsInScan =
        std::any_of(m_files.cbegin(), m_files.cend(), [&relativePath](const QVariant& item) {
            return item.toMap().value("path").toString() == relativePath;
        });
    const bool modExists =
        std::any_of(m_mods.cbegin(), m_mods.cend(), [&modKey](const QVariant& item) {
            return item.toMap().value("key").toString() == modKey;
        });
    if (!fileExistsInScan || !modExists)
        return false;
    QVariantMap override = m_overrides.value(modKey).toMap();
    override.insert(kind, relativePath);
    m_overrides.insert(modKey, override);
    applyOverrides();
    saveCache();
    emit scanResultChanged();
    return true;
}

void ModController::clearAssociation(const QString& modKey, const QString& kind) {
    if (kind != "ini" && kind != "log")
        return;
    QVariantMap override = m_overrides.value(modKey).toMap();
    override.remove(kind);
    if (override.isEmpty())
        m_overrides.remove(modKey);
    else
        m_overrides.insert(modKey, override);
    applyOverrides();
    saveCache();
    emit scanResultChanged();
}

void ModController::applyOverrides() {
    m_mods = m_baseMods;
    QSet<QString> availableFiles;
    for (const QVariant& candidate : std::as_const(m_files))
        availableFiles.insert(candidate.toMap().value("path").toString());
    for (QVariant& modValue : m_mods) {
        QVariantMap mod = modValue.toMap();
        const QVariantMap override = m_overrides.value(mod.value("key").toString()).toMap();
        for (const QString& kind : {QStringLiteral("ini"), QStringLiteral("log")}) {
            const QString chosen = override.value(kind).toString();
            if (!chosen.isEmpty() && availableFiles.contains(chosen)) {
                mod.insert(kind + "Path", chosen);
                mod.insert(kind + "Source", "manual");
            } else {
                mod.insert(kind + "Source", mod.value(kind + "Path").toString().isEmpty()
                                                ? QString{}
                                                : QStringLiteral("inferred"));
            }
            mod.insert(kind, !mod.value(kind + "Path").toString().isEmpty());
        }
        modValue = mod;
    }
}

void ModController::saveCache() {
    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    const QVariantMap cache{{"scannedAt", m_scannedAt}, {"mods", m_baseMods}, {"files", m_files}};
    settings.setValue("Mods/gamePath", m_gamePath);
    settings.setValue("Mods/cache", QString::fromUtf8(QJsonDocument::fromVariant(cache).toJson(
                                        QJsonDocument::Compact)));
    settings.setValue(
        "Mods/overrides",
        QString::fromUtf8(QJsonDocument::fromVariant(m_overrides).toJson(QJsonDocument::Compact)));
    settings.sync();
    if (settings.status() != QSettings::NoError)
        setError(QStringLiteral("Could not save mod scan to %1").arg(m_settingsFilePath));
}

void ModController::setError(const QString& error) {
    if (m_error == error)
        return;
    m_error = error;
    emit errorChanged();
}

void ModController::setScanning(bool scanning) {
    if (m_scanning == scanning)
        return;
    m_scanning = scanning;
    emit scanningChanged();
}
