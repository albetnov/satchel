#include "ModController.h"

#include "../game/GameLocator.h"
#include "ModCatalogStore.h"
#include "ModComponents.h"
#include "ModDeletionService.h"
#include "ModPackageService.h"
#include "ModScanner.h"
#include "PluginService.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDomDocument>
#include <QDomElement>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>
#include <QUuid>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <utility>

namespace {
QString cleanPath(const QString& path) {
    return QDir::cleanPath(QDir::fromNativeSeparators(path.trimmed()));
}

bool isSafeRelativePath(const QString& path) {
    const QString normalized = QDir::fromNativeSeparators(path);
    const QString clean = QDir::fromNativeSeparators(QDir::cleanPath(normalized));
    return !normalized.isEmpty() && !QDir::isAbsolutePath(normalized) && clean == normalized &&
           clean != "." && clean != ".." && !clean.startsWith(QStringLiteral("../"));
}

QVariantMap canonicalNexusAssociation(const QString& rawUrl) {
    const QUrl url(rawUrl.trimmed());
    const QString host = url.host().toLower();
    static const QRegularExpression pathPattern(
        QStringLiteral(R"(^/reddeadredemption2/mods/([0-9]+)(?:/[^/]*)?/?$)"));
    const auto match = pathPattern.match(url.path(QUrl::FullyDecoded));
    const int port = url.port(-1);
    if (url.scheme() != QStringLiteral("https") ||
        (host != QStringLiteral("nexusmods.com") && host != QStringLiteral("www.nexusmods.com")) ||
        !url.userInfo().isEmpty() || (port != -1 && port != 443) || !match.hasMatch())
        return {};

    const QString modId = match.captured(1);
    return {{"modId", modId},
            {"sourceUrl",
             QStringLiteral("https://www.nexusmods.com/reddeadredemption2/mods/%1").arg(modId)},
            {"associationSource", QStringLiteral("manual")}};
}

QString lmlFolderKey(const QString& folder) {
    QString normalized = QDir::fromNativeSeparators(folder.trimmed());
    while (normalized.startsWith(QStringLiteral("./")))
        normalized.remove(0, 2);
    return QFileInfo(normalized).fileName().toCaseFolded();
}

QString presetSettingsKey(const QString& gamePath) {
    const QByteArray hash = QCryptographicHash::hash(gamePath.toUtf8(), QCryptographicHash::Sha256);
    return QStringLiteral("Mods/presets/") + QString::fromLatin1(hash.toHex());
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QString safeModeSnapshotKey(const QString& modKey, const QString& componentKey) {
    QJsonArray identity;
    identity.append(modKey);
    identity.append(componentKey);
    return QString::fromUtf8(QJsonDocument(identity).toJson(QJsonDocument::Compact));
}

void refreshMixedAggregate(QVariantMap& mod) {
    const QVariantList components = mod.value("components").toList();
    bool allEnabled = !components.isEmpty();
    bool allDisabled = !components.isEmpty();
    bool anyEnabled = false;
    bool anyDisabled = false;
    QStringList paths;
    for (const QVariant& item : components) {
        const QVariantMap component = item.toMap();
        const QString state = component.value("state").toString();
        allEnabled &= state == "enabled";
        allDisabled &= state == "disabled";
        anyEnabled |= state == "enabled";
        anyDisabled |= state == "disabled";
        paths.append(component.value("type").toString() + " · " +
                     component.value("path").toString());
    }
    mod.insert("type", QStringLiteral("Mixed"));
    mod.insert("enabled", allEnabled);
    mod.insert("state", allEnabled    ? QStringLiteral("enabled")
                        : allDisabled ? QStringLiteral("disabled")
                                      : QStringLiteral("mixed"));
    mod.insert("path", paths.join(QStringLiteral("  |  ")));
    mod.insert("hasEnabledComponent", anyEnabled);
    mod.insert("hasDisabledComponent", anyDisabled);
    mod.insert("canToggle", false);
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
            applyImportedMetadata();
            applyOverrides();
            saveCache();
            emit scanResultChanged();
        }
        setScanning(false);
    });
    connect(
        &m_importWatcher, &QFutureWatcher<ModPackageService::ImportResult>::finished, this, [this] {
            ModPackageService::ImportResult result = m_importWatcher.result();
            setImporting(false);
            m_backupLocation = result.backupPath;
            emit backupLocationChanged();
            bool wasPlugin = false;
            bool pluginUpdated = false;
            QString pluginMessage;
            if (result.success && PluginService::isPlugin(result.mod)) {
                wasPlugin = true;
                QString applyWarning;
                for (const QVariant& existingValue : std::as_const(m_importedMods)) {
                    const QVariantMap existing = existingValue.toMap();
                    if (existing.value("key").toString() != result.mod.value("key").toString())
                        continue;
                    QString mergeError;
                    if (!PluginService::mergeUpdatedPlugin(existing, result.mod, mergeError)) {
                        QDir(result.mod.value("pluginRoot").toString()).removeRecursively();
                        result.success = false;
                        result.error = mergeError;
                    } else {
                        pluginUpdated = true;
                    }
                    break;
                }
                if (result.success && !pluginUpdated) {
                    QVariantMap plugin = result.mod;
                    const QStringList requestedTargets =
                        plugin.value("pluginTargets").toStringList();
                    const QVariantList requestedMappings = plugin.value("pluginMappings").toList();
                    plugin.insert("pluginTargets", QStringList{});
                    plugin.insert("pluginMappings", QVariantList{});
                    plugin.insert("pluginApplied", QVariantMap{});
                    if (!requestedTargets.isEmpty() &&
                        !PluginService::setTargets(plugin, requestedTargets, m_mods)) {
                        applyWarning =
                            QStringLiteral("Selected target mods were not valid for this plugin.");
                    }
                    for (const QVariant& mappingValue : requestedMappings) {
                        const QVariantMap mapping = mappingValue.toMap();
                        if (!PluginService::addMapping(plugin, mapping.value("source").toString(),
                                                       mapping.value("destination").toString())) {
                            applyWarning = QStringLiteral(
                                "One mapping during install was invalid and skipped.");
                        }
                    }
                    result.mod = plugin;
                }
                if (result.success) {
                    QVariantMap plugin = result.mod;
                    if (!plugin.value("pluginTargets").toStringList().isEmpty() &&
                        !plugin.value("pluginMappings").toList().isEmpty()) {
                        const PluginService::ApplyResult applied =
                            PluginService::apply(plugin, m_mods, m_gamePath);
                        if (!applied.success)
                            applyWarning = applied.error;
                        result.mod = plugin;
                    }
                    pluginMessage = pluginUpdated ? QStringLiteral("Plugin updated.")
                                                  : QStringLiteral("Plugin added.");
                    const QStringList appliedTargets = PluginService::appliedTargetKeys(result.mod);
                    if (!appliedTargets.isEmpty() && applyWarning.isEmpty()) {
                        pluginMessage +=
                            QStringLiteral(" Applied to %1 %2.")
                                .arg(appliedTargets.size())
                                .arg(appliedTargets.size() == 1 ? QStringLiteral("target")
                                                                : QStringLiteral("targets"));
                    }
                    if (!applyWarning.isEmpty()) {
                        pluginMessage +=
                            QStringLiteral(" Mappings were not applied: ") + applyWarning;
                        result.error = applyWarning;
                    }
                }
            }
            if (result.success) {
                bool replaced = false;
                for (QVariant& imported : m_importedMods) {
                    if (imported.toMap().value("key").toString() ==
                        result.mod.value("key").toString()) {
                        imported = result.mod;
                        replaced = true;
                        break;
                    }
                }
                if (!replaced)
                    m_importedMods.append(result.mod);
                applyImportedMetadata();
                applyOverrides();
                saveCache();
                emit scanResultChanged();
            }
            setError(result.error);
            const QString message =
                result.success ? (wasPlugin ? pluginMessage : QStringLiteral("Mod installed."))
                               : result.error;
            emit importFinished(result.success, message, result.backupPath);
        });
    connect(&m_deleteWatcher, &QFutureWatcher<ModDeletionService::Result>::finished, this, [this] {
        const ModDeletionService::Result result = m_deleteWatcher.result();
        setDeleting(false);
        if (result.changed) {
            const auto pathWasRemoved = [&result](const QString& path) {
                if (result.removedFiles.contains(path))
                    return true;
                return std::any_of(result.removedFolders.cbegin(), result.removedFolders.cend(),
                                   [&path](const QString& folder) {
                                       return path == folder ||
                                              path.startsWith(folder + QLatin1Char('/'));
                                   });
            };
            if (result.targetRemoved) {
                m_importedMods.erase(
                    std::remove_if(m_importedMods.begin(), m_importedMods.end(),
                                   [&result](const QVariant& value) {
                                       return value.toMap().value("key").toString() ==
                                              result.modKey;
                                   }),
                    m_importedMods.end());
                m_overrides.remove(result.modKey);
                m_baseMods.erase(std::remove_if(m_baseMods.begin(), m_baseMods.end(),
                                                [&result](const QVariant& value) {
                                                    return value.toMap().value("key").toString() ==
                                                           result.modKey;
                                                }),
                                 m_baseMods.end());
            } else {
                for (QVariant& value : m_importedMods) {
                    QVariantMap imported = value.toMap();
                    if (imported.value("key").toString() != result.modKey)
                        continue;
                    QVariantList members = imported.value("members").toList();
                    members.erase(std::remove_if(members.begin(), members.end(),
                                                 [&pathWasRemoved](const QVariant& member) {
                                                     return pathWasRemoved(member.toString());
                                                 }),
                                  members.end());
                    imported.insert("members", members);
                    for (const QString& kind : {QStringLiteral("ini"), QStringLiteral("log")}) {
                        if (!pathWasRemoved(imported.value(kind + "Path").toString()))
                            continue;
                        imported.insert(kind + "Path", QString{});
                        imported.insert(kind, false);
                    }
                    value = imported;
                }
                QVariantMap override = m_overrides.value(result.modKey).toMap();
                for (const QString& kind : {QStringLiteral("ini"), QStringLiteral("log")}) {
                    if (pathWasRemoved(override.value(kind).toString()))
                        override.remove(kind);
                }
                if (override.isEmpty())
                    m_overrides.remove(result.modKey);
                else
                    m_overrides.insert(result.modKey, override);
            }
            for (QVariant& value : m_baseMods) {
                QVariantMap mod = value.toMap();
                for (const QString& kind : {QStringLiteral("ini"), QStringLiteral("log")}) {
                    if (!pathWasRemoved(mod.value(kind + "Path").toString()))
                        continue;
                    mod.insert(kind + "Path", QString{});
                    mod.insert(kind, false);
                    mod.insert(kind + "Source", QString{});
                }
                value = mod;
            }
            m_files.erase(std::remove_if(m_files.begin(), m_files.end(),
                                         [&pathWasRemoved](const QVariant& value) {
                                             return pathWasRemoved(
                                                 value.toMap().value("path").toString());
                                         }),
                          m_files.end());
            applyOverrides();
            saveCache();
            emit scanResultChanged();
        }
        setError(result.error);
        if (result.changed)
            scanAsync(m_gamePath);
        emit deleteFinished(result.success,
                            result.success ? QStringLiteral("Mod deleted.") : result.error);
    });
    connect(&m_inspectionWatcher, &QFutureWatcher<ModPackageService::InspectionResult>::finished,
            this, [this] {
                const ModPackageService::InspectionResult result = m_inspectionWatcher.result();
                setInspecting(false);
                m_packageService.acceptInspection(result);
                emit packageInspected(result.preview);
            });
}

ModController::~ModController() {
    m_scanWatcher.waitForFinished();
    m_importWatcher.waitForFinished();
    m_deleteWatcher.waitForFinished();
    m_inspectionWatcher.waitForFinished();
}

QVariantList ModController::mods() const { return m_mods; }
QVariantList ModController::candidateFiles() const { return m_files; }
QVariantList ModController::presets() const { return m_presets; }
QString ModController::scannedAt() const { return m_scannedAt; }
QString ModController::gamePath() const { return m_gamePath; }
QString ModController::error() const { return m_error; }
bool ModController::scanning() const { return m_scanning; }
bool ModController::importing() const { return m_importing; }
bool ModController::inspecting() const { return m_inspecting; }
bool ModController::deleting() const { return m_deleting; }
QString ModController::backupLocation() const { return m_backupLocation; }
bool ModController::safeModeActive() const { return !m_safeModeSnapshot.isEmpty(); }

void ModController::setGamePath(const QString& path) {
    const QString normalized = cleanPath(path);
    if (m_gamePath == normalized)
        return;
    m_gamePath = normalized;
    const bool wasSafeModeActive = safeModeActive();
    m_mods.clear();
    m_presets.clear();
    m_baseMods.clear();
    m_files.clear();
    m_scannedAt.clear();
    m_overrides.clear();
    m_importedMods.clear();
    m_safeModeSnapshot.clear();
    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    const QJsonDocument savedPresets =
        QJsonDocument::fromJson(settings.value(presetSettingsKey(normalized)).toByteArray());
    if (savedPresets.isArray())
        m_presets = savedPresets.array().toVariantList();
    if (settings.value("Mods/safeModeGamePath").toString() == normalized) {
        const auto snapshot =
            QJsonDocument::fromJson(settings.value("Mods/safeModeSnapshot").toString().toUtf8());
        m_safeModeSnapshot = snapshot.object().toVariantMap();
    }
    const ModCatalogStore::State state = ModCatalogStore::load(m_settingsFilePath, normalized);
    m_overrides = state.overrides;
    m_importedMods = state.importedMods;
    if (state.hasScan) {
        m_scannedAt = state.scannedAt;
        m_baseMods = state.baseMods;
        m_files = state.files;
        applyImportedMetadata();
        applyOverrides();
    }
    setError({});
    emit gamePathChanged();
    emit scanResultChanged();
    emit presetsChanged();
    if (wasSafeModeActive != safeModeActive())
        emit safeModeChanged();
}

int ModController::safeModeAffectedCount() const {
    if (safeModeActive())
        return static_cast<int>(m_safeModeSnapshot.size());
    int count = 0;
    for (const QVariant& modValue : m_mods) {
        const QVariantMap mod = modValue.toMap();
        QVariantList components = mod.value("components").toList();
        if (components.isEmpty())
            components.append(mod);
        for (const QVariant& componentValue : components) {
            const QVariantMap component = componentValue.toMap();
            const QString type = component.value("type", mod.value("type")).toString();
            const QString state = component.value("state", mod.value("state")).toString();
            const bool canToggle = component.value("canToggle", mod.value("canToggle")).toBool();
            if (canToggle && state == "enabled" && ModComponents::isToggleableType(type))
                ++count;
        }
    }
    return count;
}

bool ModController::applySafeMode() {
    if (safeModeActive() || m_gamePath.isEmpty() || m_scanning || m_deleting || m_importing ||
        m_inspecting) {
        setError(QStringLiteral("Safe Mode is unavailable while mod work is in progress."));
        return false;
    }
    QVariantMap snapshot;
    // setModComponentEnabled rebuilds m_mods after every successful toggle, so iterate over a
    // stable copy of the inventory while applying the batch.
    const QVariantList modsToDisable = m_mods;
    for (const QVariant& modValue : modsToDisable) {
        const QVariantMap mod = modValue.toMap();
        QVariantList components = mod.value("components").toList();
        if (components.isEmpty())
            components.append(mod);
        for (const QVariant& componentValue : components) {
            const QVariantMap component = componentValue.toMap();
            const QString type = component.value("type", mod.value("type")).toString();
            const QString state = component.value("state", mod.value("state")).toString();
            const bool canToggle = component.value("canToggle", mod.value("canToggle")).toBool();
            if (!canToggle || state != "enabled" || !ModComponents::isToggleableType(type))
                continue;
            const QString componentKey = component.value("key", mod.value("key")).toString();
            const QString key = safeModeSnapshotKey(mod.value("key").toString(), componentKey);
            if (setModComponentEnabled(mod.value("key").toString(), componentKey, false))
                snapshot.insert(key, true);
        }
    }
    m_safeModeSnapshot = snapshot;
    saveSafeModeSnapshot();
    emit safeModeChanged();
    return !snapshot.isEmpty();
}

bool ModController::restoreSafeMode() {
    if (!safeModeActive())
        return false;
    const QVariantMap snapshot = m_safeModeSnapshot;
    for (auto it = snapshot.cbegin(); it != snapshot.cend(); ++it) {
        QString modKey;
        QString componentKey;
        const QJsonDocument identity = QJsonDocument::fromJson(it.key().toUtf8());
        if (identity.isArray() && identity.array().size() == 2 &&
            identity.array().at(0).isString() && identity.array().at(1).isString()) {
            modKey = identity.array().at(0).toString();
            componentKey = identity.array().at(1).toString();
        } else {
            // Older snapshots joined keys with '|', which also appears inside grouped ASI/LML
            // mod keys. Resolve legacy entries against the current inventory instead of splitting.
            for (const QVariant& modValue : m_mods) {
                const QVariantMap mod = modValue.toMap();
                const QVariantList components = mod.value("components").toList();
                for (const QVariant& componentValue : components) {
                    const QString candidateComponentKey =
                        componentValue.toMap().value("key").toString();
                    if (it.key() ==
                        mod.value("key").toString() + QLatin1Char('|') + candidateComponentKey) {
                        modKey = mod.value("key").toString();
                        componentKey = candidateComponentKey;
                        break;
                    }
                }
                if (!modKey.isEmpty())
                    break;
            }
        }
        if (!modKey.isEmpty() && !componentKey.isEmpty() &&
            setModComponentEnabled(modKey, componentKey, it.value().toBool()))
            m_safeModeSnapshot.remove(it.key());
    }
    saveSafeModeSnapshot();
    emit safeModeChanged();
    return m_safeModeSnapshot.isEmpty();
}

void ModController::saveSafeModeSnapshot() {
    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    settings.setValue("Mods/safeModeGamePath", m_gamePath);
    settings.setValue(
        "Mods/safeModeSnapshot",
        QString::fromUtf8(
            QJsonDocument::fromVariant(m_safeModeSnapshot).toJson(QJsonDocument::Compact)));
    settings.sync();
}

bool ModController::hasSavedScan(const QString& path) const {
    return ModCatalogStore::hasSavedScan(m_settingsFilePath, cleanPath(path));
}

void ModController::scanAsync(const QString& path) {
    if (m_scanning || m_deleting)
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

// QML invokes this method with the mod key and the requested display name.
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool ModController::renameMod(const QString& modKey, const QString& name) {
    setError({});
    if (m_scanning || m_importing || m_inspecting || m_deleting) {
        setError(QStringLiteral("Wait for the current mod operation to finish before renaming."));
        return false;
    }

    const auto modIt =
        std::find_if(m_mods.cbegin(), m_mods.cend(), [&modKey](const QVariant& value) {
            return value.toMap().value("key").toString() == modKey;
        });
    if (modIt == m_mods.cend()) {
        setError(QStringLiteral("This mod is no longer in the inventory. Rescan and try again."));
        return false;
    }

    const QString trimmedName = name.trimmed();
    if (trimmedName.isEmpty() || trimmedName.size() > 80) {
        setError(QStringLiteral("Enter a mod name between 1 and 80 characters."));
        return false;
    }

    QVariantMap override = m_overrides.value(modKey).toMap();
    override.insert("name", trimmedName);
    m_overrides.insert(modKey, override);
    applyOverrides();
    saveCache();
    emit scanResultChanged();
    return true;
}

bool ModController::resetModName(const QString& modKey) {
    setError({});
    if (m_scanning || m_importing || m_inspecting || m_deleting) {
        setError(QStringLiteral("Wait for the current mod operation to finish before renaming."));
        return false;
    }
    const auto modIt =
        std::find_if(m_mods.cbegin(), m_mods.cend(), [&modKey](const QVariant& value) {
            return value.toMap().value("key").toString() == modKey;
        });
    if (modIt == m_mods.cend()) {
        setError(QStringLiteral("This mod is no longer in the inventory. Rescan and try again."));
        return false;
    }
    QVariantMap override = m_overrides.value(modKey).toMap();
    override.remove("name");
    if (override.isEmpty())
        m_overrides.remove(modKey);
    else
        m_overrides.insert(modKey, override);
    applyOverrides();
    saveCache();
    emit scanResultChanged();
    return true;
}

bool ModController::deleteMod(const QString& modKey, const QStringList& associatedFiles) {
    setError({});
    if (m_scanning || m_importing || m_inspecting || m_deleting || m_gamePath.isEmpty()) {
        setError(QStringLiteral("Wait for current mod work to finish before deleting a mod."));
        return false;
    }
    const auto modIt =
        std::find_if(m_mods.cbegin(), m_mods.cend(), [&modKey](const QVariant& value) {
            return value.toMap().value("key").toString() == modKey;
        });
    if (modIt == m_mods.cend()) {
        setError(QStringLiteral("This mod is no longer in the inventory. Rescan and try again."));
        return false;
    }

    const QVariantMap mod = modIt->toMap();
    const QString gamePath = m_gamePath;
    const QString type = mod.value("type").toString();
    if (type == QStringLiteral("Plugin") && !PluginService::appliedTargetKeys(mod).isEmpty()) {
        setError(QStringLiteral("Revert this plugin from every target mod before deleting it."));
        return false;
    }
    if (type != QStringLiteral("Plugin")) {
        for (const QVariant& pluginValue : std::as_const(m_importedMods)) {
            const QVariantMap plugin = pluginValue.toMap();
            if (!PluginService::isPlugin(plugin) || !PluginService::appliedToTarget(plugin, modKey))
                continue;
            setError(QStringLiteral("Plugin “%1” is applied to this mod. Revert it from the "
                                    "plugin before deleting this mod.")
                         .arg(plugin.value("name").toString()));
            return false;
        }
    }
    const QString targetPath = QDir::fromNativeSeparators(mod.value("path").toString());
    QStringList selectedFiles = associatedFiles;
    selectedFiles.removeDuplicates();
    setDeleting(true);
    m_deleteWatcher.setFuture(
        QtConcurrent::run([gamePath, type, targetPath, selectedFiles, mod, key = modKey] {
            return ModDeletionService::remove(gamePath, type, targetPath, selectedFiles, mod, key);
        }));
    return true;
}

bool ModController::setModEnabled(const QString& modKey, bool enabled) {
    setError({});
    const auto modelIt =
        std::find_if(m_mods.cbegin(), m_mods.cend(), [&modKey](const QVariant& value) {
            return value.toMap().value("key").toString() == modKey;
        });
    if (modelIt == m_mods.cend()) {
        setError(QStringLiteral(
            "This mod is no longer in the scanned inventory. Rescan and try again."));
        return false;
    }
    const QVariantMap mod = modelIt->toMap();
    const QVariantList components = mod.value("components").toList();
    if (components.size() <= 1) {
        if (components.isEmpty()) {
            setError(QStringLiteral("This mod has no components to change."));
            return false;
        }
        return setModComponentEnabled(
            modKey, components.constFirst().toMap().value("key").toString(), enabled);
    }

    // Bundles can combine several ASI and LML components. Toggle every
    // manageable component, skipping types or states Satchel must not guess,
    // and roll back completed changes if one component fails.
    QStringList changedKeys;
    bool hasManageableComponent = false;
    for (const QVariant& componentValue : components) {
        const QVariantMap component = componentValue.toMap();
        const QString type = component.value("type").toString();
        if (!component.value("canToggle").toBool() || !ModComponents::isToggleableType(type))
            continue;
        hasManageableComponent = true;
        const QString state = component.value("state").toString();
        if (state == (enabled ? QStringLiteral("enabled") : QStringLiteral("disabled")))
            continue;
        const QString componentKey = component.value("key").toString();
        if (!setModComponentEnabled(modKey, componentKey, enabled)) {
            const QString failure = error();
            for (const QString& changedKey : changedKeys)
                setModComponentEnabled(modKey, changedKey, !enabled);
            setError(failure);
            return false;
        }
        changedKeys.append(componentKey);
    }
    if (!hasManageableComponent) {
        setError(QStringLiteral("This mod has no ASI or LML components that can be changed."));
        return false;
    }
    setError({});
    return true;
}

bool ModController::savePresets(const QVariantList& presets) {
    if (m_gamePath.isEmpty()) {
        setError(QStringLiteral("Select a game folder before saving mod presets."));
        return false;
    }
    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    const QByteArray json = QJsonDocument::fromVariant(presets).toJson(QJsonDocument::Compact);
    settings.setValue(presetSettingsKey(m_gamePath), json);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        setError(QStringLiteral("Could not save mod presets to %1.").arg(m_settingsFilePath));
        return false;
    }
    m_presets = presets;
    emit presetsChanged();
    setError({});
    return true;
}

bool ModController::setModComponentEnabled(const QString& modKey, const QString& componentKey,
                                           bool enabled) {
    setError({});
    if (m_scanning || m_deleting) {
        setError(QStringLiteral("Wait for the mod scan to finish before changing a mod."));
        return false;
    }

    auto modelIt = std::find_if(m_mods.begin(), m_mods.end(), [&modKey](const QVariant& value) {
        return value.toMap().value("key").toString() == modKey;
    });
    auto baseIt =
        std::find_if(m_baseMods.begin(), m_baseMods.end(), [&modKey](const QVariant& value) {
            return value.toMap().value("key").toString() == modKey;
        });
    if (modelIt == m_mods.end() || baseIt == m_baseMods.end()) {
        setError(QStringLiteral(
            "This mod is no longer in the scanned inventory. Rescan and try again."));
        return false;
    }

    QVariantMap mod = modelIt->toMap();
    QVariantList components = mod.value("components").toList();
    auto componentIt =
        std::find_if(components.begin(), components.end(), [&componentKey](const QVariant& value) {
            return value.toMap().value("key").toString() == componentKey;
        });
    if (componentIt == components.end()) {
        setError(QStringLiteral("This component is no longer in the mod. Rescan and try again."));
        return false;
    }
    QVariantMap component = componentIt->toMap();
    if (!component.value("canToggle").toBool()) {
        const QString hint = component.value("toggleHint").toString();
        setError(hint.isEmpty() ? QStringLiteral("This mod's enabled state cannot be managed.")
                                : hint);
        return false;
    }

    const QString state = component.value("state").toString();
    const bool currentlyEnabled = state == "enabled";
    if (currentlyEnabled == enabled)
        return true;

    QString updatedPath = component.value("path").toString();
    if (component.value("type").toString() == "ASI") {
        if (!isSafeRelativePath(updatedPath) || updatedPath.contains('/')) {
            setError(QStringLiteral("The ASI path is not a safe game-folder path."));
            return false;
        }

        const QString currentName = QFileInfo(updatedPath).fileName();
        QString nextName;
        if (enabled) {
            if (!currentName.endsWith(QStringLiteral(".asi.disabled"), Qt::CaseInsensitive)) {
                setError(
                    QStringLiteral("The disabled ASI filename has changed. Rescan and try again."));
                return false;
            }
            nextName = currentName.left(currentName.size() - 9);
        } else {
            if (currentName.endsWith(QStringLiteral(".asi.disabled"), Qt::CaseInsensitive) ||
                !currentName.endsWith(QStringLiteral(".asi"), Qt::CaseInsensitive)) {
                setError(QStringLiteral("The ASI filename has changed. Rescan and try again."));
                return false;
            }
            nextName = currentName + QStringLiteral(".disabled");
        }

        const QDir root(m_gamePath);
        const QString sourcePath = root.filePath(currentName);
        const QString destinationPath = root.filePath(nextName);
        const QFileInfo sourceInfo(sourcePath);
        const QFileInfo destinationInfo(destinationPath);
        if (!sourceInfo.exists() || !sourceInfo.isFile() || sourceInfo.isSymLink()) {
            setError(QStringLiteral(
                "The ASI file is missing or is a symbolic link. Rescan and try again."));
            return false;
        }
        if (destinationInfo.exists() || destinationInfo.isSymLink()) {
            setError(
                QStringLiteral("Cannot toggle this ASI because %1 already exists.").arg(nextName));
            return false;
        }
        QFile source(sourcePath);
        if (!source.rename(destinationPath)) {
            setError(
                QStringLiteral("Could not rename %1: %2").arg(currentName, source.errorString()));
            return false;
        }
        updatedPath = std::move(nextName);
    } else if (ModComponents::isDirectLmlType(component.value("type").toString())) {
        if (!isSafeRelativePath(updatedPath) || !ModComponents::isDirectLmlPath(updatedPath)) {
            setError(QStringLiteral("The direct LML file path is not safe."));
            return false;
        }
        const QString currentPath = QDir::fromNativeSeparators(updatedPath);
        QString nextPath;
        if (enabled) {
            if (!currentPath.endsWith(QStringLiteral(".disabled"), Qt::CaseInsensitive)) {
                setError(QStringLiteral(
                    "The disabled LML file name has changed. Rescan and try again."));
                return false;
            }
            nextPath = currentPath.left(currentPath.size() - 9);
        } else {
            if (currentPath.endsWith(QStringLiteral(".disabled"), Qt::CaseInsensitive)) {
                setError(QStringLiteral("The LML file is already disabled. Rescan and try again."));
                return false;
            }
            nextPath = currentPath + QStringLiteral(".disabled");
        }
        if (!ModComponents::isDirectLmlPath(nextPath)) {
            setError(QStringLiteral("The direct LML file path is not safe."));
            return false;
        }
        const QDir root(m_gamePath);
        const QFileInfo sourceInfo(root.filePath(currentPath));
        const QFileInfo destinationInfo(root.filePath(nextPath));
        if (!sourceInfo.exists() || !sourceInfo.isFile() || sourceInfo.isSymLink()) {
            setError(QStringLiteral(
                "The direct LML file is missing or is a symbolic link. Rescan and try again."));
            return false;
        }
        if (destinationInfo.exists() || destinationInfo.isSymLink()) {
            setError(QStringLiteral("Cannot toggle this LML file because %1 already exists.")
                         .arg(QFileInfo(nextPath).fileName()));
            return false;
        }
        QFile sourceFile(root.filePath(currentPath));
        if (!sourceFile.rename(root.filePath(nextPath))) {
            setError(QStringLiteral("Could not rename %1: %2")
                         .arg(currentPath, sourceFile.errorString()));
            return false;
        }
        updatedPath = std::move(nextPath);
    } else if (component.value("type").toString() == "LML") {
        if (!setLmlEnabled(updatedPath, enabled))
            return false;
    } else {
        setError(QStringLiteral("This mod type does not support enable and disable."));
        return false;
    }

    component.insert("path", updatedPath);
    component.insert("enabled", enabled);
    component.insert("state", enabled ? QStringLiteral("enabled") : QStringLiteral("disabled"));
    *componentIt = component;
    QVariantMap baseMod = baseIt->toMap();
    baseMod.insert("components", components);
    if (components.size() == 1) {
        baseMod.insert("path", updatedPath);
        baseMod.insert("enabled", enabled);
        baseMod.insert("state", component.value("state"));
    } else {
        refreshMixedAggregate(baseMod);
    }
    *baseIt = baseMod;
    for (QVariant& importedValue : m_importedMods) {
        QVariantMap imported = importedValue.toMap();
        if (imported.value("key").toString() != modKey)
            continue;
        importedValue = baseMod;
        break;
    }
    applyOverrides();
    saveCache();
    emit scanResultChanged();
    return true;
}

bool ModController::setLmlEnabled(const QString& relativePath, bool enabled) {
    if (!isSafeRelativePath(relativePath) ||
        !QDir::fromNativeSeparators(relativePath).startsWith(QStringLiteral("lml/"))) {
        setError(QStringLiteral("The LML folder path is not safe."));
        return false;
    }

    const QDir root(m_gamePath);
    const QFileInfo lmlInfo(root.filePath(QStringLiteral("lml")));
    const QFileInfo folderInfo(root.filePath(relativePath));
    if (!lmlInfo.isDir() || lmlInfo.isSymLink() || !folderInfo.isDir() || folderInfo.isSymLink()) {
        setError(QStringLiteral(
            "The LML folder is missing or is a symbolic link. Rescan and try again."));
        return false;
    }

    const QString xmlPath = root.filePath(QStringLiteral("lml/mods.xml"));
    const QFileInfo xmlInfo(xmlPath);
    if (!xmlInfo.exists() || !xmlInfo.isFile() || xmlInfo.isSymLink()) {
        setError(QStringLiteral("lml/mods.xml is missing or is a symbolic link."));
        return false;
    }

    QFile xmlFile(xmlPath);
    if (!xmlFile.open(QIODevice::ReadOnly)) {
        setError(QStringLiteral("Could not read lml/mods.xml: %1").arg(xmlFile.errorString()));
        return false;
    }

    QDomDocument document;
    const QDomDocument::ParseResult parseResult =
        document.setContent(&xmlFile, QDomDocument::ParseOption::PreserveSpacingOnlyNodes);
    xmlFile.close();
    if (!parseResult) {
        setError(QStringLiteral("Could not parse lml/mods.xml: %1").arg(parseResult.errorMessage));
        return false;
    }

    const QString folderKey = QFileInfo(relativePath).fileName().toCaseFolded();
    QDomElement target;
    int matchCount = 0;
    const QDomNodeList nodes = document.elementsByTagName(QStringLiteral("Mod"));
    for (int index = 0; index < nodes.size(); ++index) {
        const QDomElement modElement = nodes.at(index).toElement();
        if (lmlFolderKey(modElement.attribute(QStringLiteral("folder"))) != folderKey)
            continue;
        target = modElement;
        ++matchCount;
    }
    if (matchCount != 1) {
        setError(matchCount == 0 ? QStringLiteral("No matching entry exists in lml/mods.xml.")
                                 : QStringLiteral("Duplicate entries exist in lml/mods.xml."));
        return false;
    }

    QDomElement enabledElement = target.firstChildElement(QStringLiteral("Enabled"));
    if (enabledElement.isNull()) {
        setError(QStringLiteral("The LML entry has no enabled state in lml/mods.xml."));
        return false;
    }
    const QString currentValue = enabledElement.text().trimmed().toCaseFolded();
    if (currentValue != "true" && currentValue != "false") {
        setError(QStringLiteral("The enabled state in lml/mods.xml is not readable."));
        return false;
    }

    while (!enabledElement.firstChild().isNull())
        enabledElement.removeChild(enabledElement.firstChild());
    enabledElement.appendChild(
        document.createTextNode(enabled ? QStringLiteral("true") : QStringLiteral("false")));

    QSaveFile output(xmlPath);
    if (!output.open(QIODevice::WriteOnly)) {
        setError(QStringLiteral("Could not update lml/mods.xml: %1").arg(output.errorString()));
        return false;
    }
    const QByteArray contents = document.toByteArray(2);
    if (output.write(contents) != contents.size() || !output.commit()) {
        setError(QStringLiteral("Could not save lml/mods.xml: %1").arg(output.errorString()));
        return false;
    }
    return true;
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

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool ModController::setNexusAssociation(const QString& modKey, const QString& pageUrl) {
    setError({});
    if (m_scanning || m_importing || m_inspecting || m_deleting) {
        setError(QStringLiteral(
            "Wait for the current mod operation to finish before changing its Nexus link."));
        return false;
    }
    const auto modIt =
        std::find_if(m_mods.cbegin(), m_mods.cend(), [&modKey](const QVariant& item) {
            return item.toMap().value("key").toString() == modKey;
        });
    if (modIt == m_mods.cend()) {
        setError(QStringLiteral("This mod is no longer in the inventory. Rescan and try again."));
        return false;
    }

    QVariantMap association = canonicalNexusAssociation(pageUrl);
    if (association.isEmpty()) {
        setError(
            QStringLiteral("Enter a valid HTTPS Nexus Mods page URL for Red Dead Redemption 2."));
        return false;
    }
    const QString canonicalUrl = association.value("sourceUrl").toString();
    const QVariantMap existingNexus = modIt->toMap().value("nexus").toMap();
    if (existingNexus.value("modId").toString() == association.value("modId").toString()) {
        association = existingNexus;
        association.insert("sourceUrl", canonicalUrl);
        association.insert("associationSource", QStringLiteral("manual"));
    }
    QVariantMap override = m_overrides.value(modKey).toMap();
    const bool hadOverride = m_overrides.contains(modKey);
    const QVariantMap previousOverride = override;
    override.insert("nexus", association);
    m_overrides.insert(modKey, override);
    applyOverrides();
    if (!saveCache()) {
        if (hadOverride)
            m_overrides.insert(modKey, previousOverride);
        else
            m_overrides.remove(modKey);
        applyOverrides();
        return false;
    }
    emit scanResultChanged();
    return true;
}

bool ModController::clearNexusAssociation(const QString& modKey) {
    setError({});
    if (m_scanning || m_importing || m_inspecting || m_deleting) {
        setError(QStringLiteral(
            "Wait for the current mod operation to finish before changing its Nexus link."));
        return false;
    }
    const bool modExists =
        std::any_of(m_mods.cbegin(), m_mods.cend(), [&modKey](const QVariant& item) {
            return item.toMap().value("key").toString() == modKey;
        });
    if (!modExists) {
        setError(QStringLiteral("This mod is no longer in the inventory. Rescan and try again."));
        return false;
    }

    QVariantMap override = m_overrides.value(modKey).toMap();
    const bool hadOverride = m_overrides.contains(modKey);
    const QVariantMap previousOverride = override;
    // An empty value intentionally masks source metadata inherited from a Nexus install.
    override.insert("nexus", QVariantMap{});
    m_overrides.insert(modKey, override);
    applyOverrides();
    if (!saveCache()) {
        if (hadOverride)
            m_overrides.insert(modKey, previousOverride);
        else
            m_overrides.remove(modKey);
        applyOverrides();
        return false;
    }
    emit scanResultChanged();
    return true;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QVariantMap ModController::inspectPackage(const QString& sourcePath, const QString& target,
                                          const QString& modName) {
    if (m_importing || m_deleting || m_gamePath.isEmpty())
        return {
            {"error", QStringLiteral("Select a game folder and wait for current work to finish.")}};
    const QString stagePath = m_packageService.beginInspection();
    if (stagePath.isEmpty())
        return {{"error", QStringLiteral("Could not create a temporary package folder.")}};
    const ModPackageService::InspectionResult inspection =
        ModPackageService::inspect(sourcePath, stagePath);
    m_packageService.acceptInspection(inspection);
    if (!inspection.preview.value("error").toString().isEmpty())
        return inspection.preview;
    const QStringList files = m_packageService.includedPackageFiles();
    const QStringList sourceFiles = m_packageService.packageFiles();
    bool topAsi = false, topInstallXml = false;
    for (const QString& file : files) {
        const QString normalized = QDir::fromNativeSeparators(file);
        if (!normalized.contains('/')) {
            topAsi |= normalized.endsWith(".asi", Qt::CaseInsensitive);
            topInstallXml |= normalized.compare("install.xml", Qt::CaseInsensitive) == 0;
        }
    }
    const bool lmlRoot = ModPackageService::hasLmlRoot(files);
    const bool lmlEvidence = topInstallXml || lmlRoot;
    const QString suggestion = ModPackageService::suggestedTarget(files, topAsi, lmlEvidence);
    const bool hasLmlRoot = ModPackageService::hasLmlRoot(files);
    const QString lmlFolder = ModPackageService::lmlFolder(files);
    QVariantList conflicts;
    if (target == "ASI" || target == "LML" || target == "MIXED" || target == "FOMOD") {
        const QString folderName = QFileInfo(modName.trimmed()).fileName();
        if (folderName.isEmpty() || folderName == "." || folderName == "..")
            return {{"error", QStringLiteral("Enter a valid mod name.")}};
        const QStringList lmlFolders = ModPackageService::lmlFolders(files);
        QSet<QString> installedLmlFolders;
        for (const QString& file : files) {
            for (const QString& dest : ModPackageService::destinationsForTarget(
                     file, target, folderName, hasLmlRoot, lmlFolder, lmlFolders,
                     m_packageService.fomodDestinations(), m_packageService.fomodBasePath())) {
                if (QFileInfo::exists(QDir(m_gamePath).filePath(dest)))
                    conflicts.append(dest);
                const QStringList parts = dest.split('/');
                if (parts.size() >= 3 &&
                    parts.constFirst().compare("lml", Qt::CaseInsensitive) == 0)
                    installedLmlFolders.insert(parts.at(1));
            }
        }
        if (!installedLmlFolders.isEmpty()) {
            for (const QString& folder : std::as_const(installedLmlFolders)) {
                if (QFileInfo(QDir(m_gamePath).filePath("lml/" + folder)).exists())
                    conflicts.append("lml/" + folder + "/ (folder already exists)");
            }
            if (QFileInfo::exists(QDir(m_gamePath).filePath("lml/mods.xml")))
                conflicts.append("lml/mods.xml (LML registration)");
        }
    }
    return {{"error", QString{}},
            {"suggestedTarget", suggestion},
            {"suggestedName", ModPackageService::suggestedName(files)},
            {"candidateFolders", ModPackageService::folders(files)},
            {"lmlFolders", ModPackageService::lmlFolders(files)},
            {"mixedLayout", ModPackageService::hasMixedLayout(files)},
            {"conflicts", conflicts},
            {"files", sourceFiles},
            {"sourceFiles", m_packageService.packageRootFiles()},
            {"includedFiles", files},
            {"includedCount", files.size()},
            {"count", sourceFiles.size()}};
}

void ModController::inspectPackageAsync(const QString& sourcePath) {
    if (m_inspecting || m_importing || m_scanning || m_deleting) {
        emit packageInspected(
            {{"error", QStringLiteral("Wait for current work to finish first.")}});
        return;
    }
    if (m_gamePath.isEmpty()) {
        emit packageInspected({{"error", QStringLiteral("Select a game folder first.")}});
        return;
    }
    const QString stagePath = m_packageService.beginInspection();
    if (stagePath.isEmpty()) {
        emit packageInspected(
            {{"error", QStringLiteral("Could not create a temporary package folder.")}});
        return;
    }
    setError({});
    setInspecting(true);
    m_inspectionWatcher.setFuture(QtConcurrent::run(
        [path = sourcePath, stagePath] { return ModPackageService::inspect(path, stagePath); }));
}

// QML supplies the source path and the folder selected inside that source.
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QVariantMap ModController::inspectPackageFolder(const QString& sourcePath,
                                                const QString& relativeFolder) {
    if (m_inspecting || m_importing || m_deleting)
        return {{"error", QStringLiteral("Wait for current work to finish first.")}};
    return m_packageService.inspectFolder(sourcePath, relativeFolder);
}

// QML supplies an installation target and a display name.
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QVariantMap ModController::previewTarget(const QString& target, const QString& modName) const {
    return m_packageService.previewTarget(m_gamePath, target, modName);
}

QStringList ModController::packageSourceFiles() const {
    return m_packageService.packageRootFiles();
}

QStringList ModController::packageIncludedFiles() const {
    return m_packageService.includedPackageFiles();
}

bool ModController::setPackageFileIncluded(const QString& relativePath, bool included) {
    return m_packageService.setPackageFileIncluded(relativePath, included);
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool ModController::setFomodPluginSelected(int stepIndex, int groupIndex, int pluginIndex,
                                           bool selected) {
    return m_packageService.setFomodPluginSelected(stepIndex, groupIndex, pluginIndex, selected);
}

bool ModController::clearFomodGroup(int stepIndex, int groupIndex) {
    return m_packageService.clearFomodGroup(stepIndex, groupIndex);
}

QVariantMap ModController::readPackageText(const QString& relativePath) const {
    return m_packageService.readPackageText(relativePath);
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
void ModController::importPackage(const QString& sourcePath, const QString& target,
                                  const QString& modName, const QVariantMap& sourceMetadata) {
    if (m_importing || m_deleting || !m_packageService.hasInspection() ||
        !m_packageService.matchesSource(sourcePath) ||
        m_packageService.includedPackageFiles().isEmpty() ||
        (target != "ASI" && target != "LML" && target != "MIXED" && target != "FOMOD" &&
         target != "PLUGIN")) {
        const QString message =
            m_packageService.includedPackageFiles().isEmpty()
                ? QStringLiteral("Include at least one package file before installing.")
                : QStringLiteral(
                      "Preview a valid package and choose an installation target first.");
        setError(message);
        emit importFinished(false, message, {});
        return;
    }
    const QString gamePath = m_gamePath;
    const QString staged = m_packageService.stagedPackage();
    const QString sourceName = sourceMetadata.value("fileName").toString().isEmpty()
                                   ? QFileInfo(sourcePath).fileName()
                                   : sourceMetadata.value("fileName").toString();
    const QStringList includedFiles = m_packageService.includedPackageFiles();
    const bool hasLmlRoot = ModPackageService::hasLmlRoot(includedFiles);
    QString lmlFolder = m_packageService.selectedLmlFolder();
    if (lmlFolder.isEmpty())
        lmlFolder = ModPackageService::lmlFolder(includedFiles);
    const QStringList lmlFolders = ModPackageService::lmlFolders(includedFiles);
    const QString name = QFileInfo(modName.trimmed()).fileName();
    if (name.isEmpty()) {
        const QString message = QStringLiteral("Enter a valid mod name.");
        setError(message);
        emit importFinished(false, message, {});
        return;
    }
    const QString backup = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) +
                           "/backups/" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    setError({});
    setImporting(true);
    QVariantMap metadata = sourceMetadata;
    const QStringList pluginTargets = metadata.take("pluginTargets").toStringList();
    const QVariantList pluginMappings = metadata.take("pluginMappings").toList();
    const QHash<QString, QString> fomodDestinations = target == QStringLiteral("FOMOD")
                                                          ? m_packageService.fomodDestinations()
                                                          : QHash<QString, QString>{};
    const QString fomodBasePath =
        target == QStringLiteral("FOMOD") ? m_packageService.fomodBasePath() : QString{};
    const QString pluginRootPath =
        target == QStringLiteral("PLUGIN")
            ? QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/plugins/" +
                  QUuid::createUuid().toString(QUuid::WithoutBraces)
            : QString{};
    m_importWatcher.setFuture(
        QtConcurrent::run([gamePath, staged, target, name, sourceName, backup, hasLmlRoot,
                           lmlFolder, lmlFolders, includedFiles, metadata, pluginTargets,
                           pluginMappings, fomodDestinations, fomodBasePath, pluginRootPath] {
            return ModPackageService::install({gamePath, staged, target, name, sourceName, backup,
                                               hasLmlRoot, lmlFolder, lmlFolders, includedFiles,
                                               metadata, fomodDestinations, fomodBasePath,
                                               pluginRootPath, pluginTargets, pluginMappings});
        }));
}

void ModController::setImporting(bool value) {
    if (m_importing == value)
        return;
    m_importing = value;
    emit importingChanged();
}

void ModController::setInspecting(bool value) {
    if (m_inspecting == value)
        return;
    m_inspecting = value;
    emit inspectingChanged();
}

void ModController::setDeleting(bool value) {
    if (m_deleting == value)
        return;
    m_deleting = value;
    emit deletingChanged();
}

void ModController::applyImportedMetadata() {
    ModCatalogStore::applyImportedMetadata(m_baseMods, m_files, m_importedMods, m_gamePath);
}

void ModController::applyOverrides() {
    m_mods = ModCatalogStore::applyOverrides(m_baseMods, m_files, m_overrides);
    QHash<QString, QVariantList> modifiedByPlugins;
    for (const QVariant& importedValue : std::as_const(m_importedMods)) {
        const QVariantMap plugin = importedValue.toMap();
        if (!PluginService::isPlugin(plugin))
            continue;
        const QVariantMap applied = plugin.value("pluginApplied").toMap();
        for (auto it = applied.cbegin(); it != applied.cend(); ++it) {
            const QVariantMap record = it.value().toMap();
            modifiedByPlugins[it.key()].append(
                QVariantMap{{"key", plugin.value("key")},
                            {"name", plugin.value("name")},
                            {"status", record.value("status").toString()}});
        }
    }
    for (QVariant& modValue : m_mods) {
        QVariantMap mod = modValue.toMap();
        if (PluginService::isPlugin(mod)) {
            mod.insert("pluginTargetRoot", QString{});
            if (!mod.contains("pluginMappings"))
                mod.insert("pluginMappings", QVariantList{});
            if (!mod.contains("pluginTargets"))
                mod.insert("pluginTargets", QStringList{});
            if (!mod.contains("pluginApplied"))
                mod.insert("pluginApplied", QVariantMap{});
            mod.insert("modifiedByPlugins", QVariantList{});
        } else {
            mod.insert("pluginTargetRoot", PluginService::targetRoot(mod));
            mod.insert("modifiedByPlugins", modifiedByPlugins.value(mod.value("key").toString()));
        }
        modValue = mod;
    }
}

int ModController::pluginIndex(const QString& modKey) const {
    for (qsizetype index = 0; index < m_importedMods.size(); ++index) {
        const QVariantMap mod = m_importedMods.at(index).toMap();
        if (mod.value("key").toString() == modKey && PluginService::isPlugin(mod))
            return static_cast<int>(index);
    }
    return -1;
}

bool ModController::pluginMutationAllowed() {
    if (m_scanning || m_importing || m_inspecting || m_deleting || m_gamePath.isEmpty()) {
        setError(QStringLiteral("Wait for current mod work to finish before changing a plugin."));
        return false;
    }
    return true;
}

bool ModController::persistPluginMutation(int index, const QVariantMap& plugin) {
    if (index < 0 || index >= m_importedMods.size())
        return false;
    m_importedMods[index] = plugin;
    applyImportedMetadata();
    applyOverrides();
    const bool saved = saveCache();
    emit scanResultChanged();
    return saved;
}

QStringList ModController::pluginTargetFiles(const QString& modKey) const {
    for (const QVariant& modValue : m_mods) {
        const QVariantMap mod = modValue.toMap();
        if (mod.value("key").toString() != modKey || PluginService::isPlugin(mod))
            continue;
        return PluginService::targetFiles(m_gamePath, mod);
    }
    return {};
}

bool ModController::setPluginTargets(const QString& modKey, const QStringList& targetKeys) {
    setError({});
    if (!pluginMutationAllowed())
        return false;
    const int index = pluginIndex(modKey);
    if (index < 0) {
        setError(QStringLiteral("This plugin is no longer in the inventory."));
        return false;
    }
    QVariantMap plugin = m_importedMods.at(index).toMap();
    if (!PluginService::setTargets(plugin, targetKeys, m_mods)) {
        setError(QStringLiteral("Choose valid non-plugin target mods."));
        return false;
    }
    return persistPluginMutation(index, plugin);
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool ModController::addPluginMapping(const QString& modKey, const QString& source,
                                     const QString& destination) {
    setError({});
    if (!pluginMutationAllowed())
        return false;
    const int index = pluginIndex(modKey);
    if (index < 0) {
        setError(QStringLiteral("This plugin is no longer in the inventory."));
        return false;
    }
    QVariantMap plugin = m_importedMods.at(index).toMap();
    if (!PluginService::addMapping(plugin, source, destination)) {
        setError(QStringLiteral("Choose a plugin source file or folder and a safe destination "
                                "relative to the target."));
        return false;
    }
    return persistPluginMutation(index, plugin);
}

bool ModController::updatePluginMapping(const QString& modKey, int mappingIndex,
                                        const QString& destination) {
    setError({});
    if (!pluginMutationAllowed())
        return false;
    const int index = pluginIndex(modKey);
    if (index < 0) {
        setError(QStringLiteral("This plugin is no longer in the inventory."));
        return false;
    }
    QVariantMap plugin = m_importedMods.at(index).toMap();
    if (!PluginService::updateMapping(plugin, mappingIndex, destination)) {
        setError(QStringLiteral("Enter a safe destination path relative to the target."));
        return false;
    }
    return persistPluginMutation(index, plugin);
}

bool ModController::removePluginMapping(const QString& modKey, int mappingIndex) {
    setError({});
    if (!pluginMutationAllowed())
        return false;
    const int index = pluginIndex(modKey);
    if (index < 0) {
        setError(QStringLiteral("This plugin is no longer in the inventory."));
        return false;
    }
    QVariantMap plugin = m_importedMods.at(index).toMap();
    if (!PluginService::removeMapping(plugin, mappingIndex)) {
        setError(QStringLiteral("That mapping no longer exists."));
        return false;
    }
    return persistPluginMutation(index, plugin);
}

bool ModController::applyPluginMappings(const QString& modKey) {
    setError({});
    if (!pluginMutationAllowed())
        return false;
    const int index = pluginIndex(modKey);
    if (index < 0) {
        setError(QStringLiteral("This plugin is no longer in the inventory."));
        return false;
    }
    QVariantMap plugin = m_importedMods.at(index).toMap();
    const PluginService::ApplyResult result = PluginService::apply(plugin, m_mods, m_gamePath);
    if (result.changed)
        persistPluginMutation(index, plugin);
    setError(result.error);
    return result.success;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool ModController::revertPluginTarget(const QString& modKey, const QString& targetKey) {
    setError({});
    if (!pluginMutationAllowed())
        return false;
    const int index = pluginIndex(modKey);
    if (index < 0) {
        setError(QStringLiteral("This plugin is no longer in the inventory."));
        return false;
    }
    QVariantMap plugin = m_importedMods.at(index).toMap();
    const PluginService::ApplyResult result =
        PluginService::revertTarget(plugin, m_mods, m_gamePath, targetKey);
    if (result.changed)
        persistPluginMutation(index, plugin);
    setError(result.error);
    return result.success;
}

bool ModController::saveCache() {
    const bool saved = ModCatalogStore::save(m_settingsFilePath, m_gamePath, m_scannedAt,
                                             m_baseMods, m_files, m_overrides, m_importedMods);
    if (!saved)
        setError(QStringLiteral("Could not save mod scan to %1").arg(m_settingsFilePath));
    return saved;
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
