#include "ModController.h"

#include "../dependencies/ArchiveExtractor.h"
#include "../dependencies/FileTransaction.h"
#include "../game/GameLocator.h"
#include "ModScanner.h"

#include <QDir>
#include <QDirIterator>
#include <QDomDocument>
#include <QDomElement>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <utility>

namespace {
QString cleanPath(const QString& path) {
    return QDir::cleanPath(QDir::fromNativeSeparators(path.trimmed()));
}

QVariantMap readJsonMap(const QVariant& value) {
    const auto doc = QJsonDocument::fromJson(value.toString().toUtf8());
    return doc.object().toVariantMap();
}

bool isSafeRelativePath(const QString& path) {
    const QString normalized = QDir::fromNativeSeparators(path);
    const QString clean = QDir::cleanPath(normalized);
    return !normalized.isEmpty() && !QDir::isAbsolutePath(normalized) && clean == normalized &&
           clean != "." && clean != ".." && !clean.startsWith(QStringLiteral("../"));
}

bool containsSymlink(const QDir& root, const QString& relativePath) {
    QString currentPath = root.absolutePath();
    const QString normalized = QDir::fromNativeSeparators(relativePath);
    const QStringList parts = normalized.split('/', Qt::SkipEmptyParts);
    for (const QString& part : parts) {
        currentPath = QDir(currentPath).filePath(part);
        if (QFileInfo(currentPath).isSymLink())
            return true;
    }
    return false;
}

bool containsSymlinkInTree(const QString& directoryPath) {
    QDirIterator iterator(directoryPath, QDir::AllEntries | QDir::NoDotAndDotDot,
                          QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        iterator.next();
        const QFileInfo item = iterator.fileInfo();
        if (item.isSymLink() || (!item.isDir() && !item.isFile()))
            return true;
    }
    return false;
}

QString lmlFolderKey(const QString& folder) {
    QString normalized = QDir::fromNativeSeparators(folder.trimmed());
    while (normalized.startsWith(QStringLiteral("./")))
        normalized.remove(0, 2);
    return QFileInfo(normalized).fileName().toCaseFolded();
}

bool packageHasLmlRoot(const QStringList& files) {
    return std::any_of(files.cbegin(), files.cend(), [](const QString& file) {
        return QDir::fromNativeSeparators(file).startsWith(QStringLiteral("lml/"),
                                                           Qt::CaseInsensitive);
    });
}

bool packageHasRootAsi(const QStringList& files) {
    return std::any_of(files.cbegin(), files.cend(), [](const QString& file) {
        const QString normalized = QDir::fromNativeSeparators(file);
        return !normalized.contains('/') &&
               normalized.endsWith(QStringLiteral(".asi"), Qt::CaseInsensitive);
    });
}

QString packageLmlFolder(const QStringList& files);

int packageLmlFolderCount(const QStringList& files) {
    QSet<QString> folders;
    for (const QString& file : files) {
        const QString relative = QDir::fromNativeSeparators(file);
        if (!relative.startsWith(QStringLiteral("lml/"), Qt::CaseInsensitive))
            continue;
        const QString contents = relative.mid(4);
        const qsizetype separator = contents.indexOf('/');
        if (separator > 0)
            folders.insert(contents.left(separator).toCaseFolded());
    }
    return folders.size();
}

bool packageHasMixedLayout(const QStringList& files) {
    return packageHasRootAsi(files) && packageHasLmlRoot(files) && packageLmlFolderCount(files) > 0;
}

QStringList packageLmlFolders(const QStringList& files) {
    QHash<QString, QString> folders;
    for (const QString& file : files) {
        const QString relative = QDir::fromNativeSeparators(file);
        if (!relative.startsWith(QStringLiteral("lml/"), Qt::CaseInsensitive))
            continue;
        const QString contents = relative.mid(4);
        const qsizetype separator = contents.indexOf('/');
        if (separator > 0)
            folders.insert(contents.left(separator).toCaseFolded(), contents.left(separator));
    }
    QStringList result = folders.values();
    result.sort(Qt::CaseInsensitive);
    return result;
}

QString suggestedPackageTarget(const QStringList& files, bool topAsi, bool lmlEvidence) {
    if (packageHasMixedLayout(files) && packageLmlFolderCount(files) == 1)
        return QStringLiteral("MIXED");
    if (topAsi != lmlEvidence)
        return topAsi ? QStringLiteral("ASI") : QStringLiteral("LML");
    return {};
}

QString packageLmlFolder(const QStringList& files) {
    for (const QString& file : files) {
        const QString relative = QDir::fromNativeSeparators(file);
        if (!relative.startsWith(QStringLiteral("lml/"), Qt::CaseInsensitive))
            continue;
        const QString contents = relative.mid(4);
        const qsizetype separator = contents.indexOf('/');
        if (separator > 0)
            return contents.left(separator);
    }
    return {};
}

QString firstPackageFolder(const QStringList& files) {
    for (const QString& file : files) {
        const QString normalized = QDir::fromNativeSeparators(file);
        const qsizetype separator = normalized.indexOf('/');
        if (separator > 0)
            return normalized.left(separator);
    }
    return {};
}

QStringList packageFolders(const QStringList& files) {
    QSet<QString> folders;
    for (const QString& file : files) {
        const QString normalized = QDir::fromNativeSeparators(file);
        const QStringList components = normalized.split('/', Qt::SkipEmptyParts);
        QString folder;
        for (qsizetype index = 0; index + 1 < components.size(); ++index) {
            if (!folder.isEmpty())
                folder += QLatin1Char('/');
            folder += components.at(index);
            folders.insert(folder);
        }
    }
    QStringList result = folders.values();
    result.sort(Qt::CaseInsensitive);
    return result;
}

QString lmlFolderNameInPath(const QString& path) {
    const QStringList components = QDir::fromNativeSeparators(path).split('/', Qt::SkipEmptyParts);
    for (qsizetype index = 0; index + 1 < components.size(); ++index) {
        if (components.at(index).compare(QStringLiteral("lml"), Qt::CaseInsensitive) == 0)
            return components.at(index + 1);
    }
    return {};
}

QString suggestedPackageName(const QStringList& files) {
    for (const QString& file : files) {
        const QString normalized = QDir::fromNativeSeparators(file);
        if (!normalized.endsWith(QStringLiteral(".asi"), Qt::CaseInsensitive))
            continue;
        return QFileInfo(normalized).completeBaseName();
    }
    return packageLmlFolder(files);
}

// File path and target are distinct values supplied by the package preview.
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QString packagePathForTarget(const QString& file, const QString& target, bool hasLmlRoot,
                             const QString& lmlFolder) {
    QString relative = QDir::fromNativeSeparators(file);
    if (target == QStringLiteral("LML")) {
        if (hasLmlRoot && relative.startsWith(QStringLiteral("lml/"), Qt::CaseInsensitive))
            relative.remove(0, 4);
        const QString wrappedFolder = lmlFolder + QLatin1Char('/');
        if (!lmlFolder.isEmpty() && relative.startsWith(wrappedFolder, Qt::CaseInsensitive))
            relative.remove(0, wrappedFolder.size());
    }
    return relative;
}

QString packagePathForMixedTarget(const QString& file, const QString& modName,
                                  const QString& lmlFolder) {
    QString relative = QDir::fromNativeSeparators(file);
    if (relative.compare(QStringLiteral("install.xml"), Qt::CaseInsensitive) == 0)
        return QStringLiteral("lml/") + modName + QStringLiteral("/install.xml");
    if (relative.startsWith(QStringLiteral("lml/"), Qt::CaseInsensitive)) {
        relative.remove(0, 4);
        const QString wrapper = lmlFolder + QLatin1Char('/');
        if (relative.startsWith(wrapper, Qt::CaseInsensitive))
            relative.remove(0, wrapper.size());
        return QStringLiteral("lml/") + modName + QLatin1Char('/') + relative;
    }
    return relative;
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
    connect(&m_importWatcher, &QFutureWatcher<ImportResult>::finished, this, [this] {
        const ImportResult result = m_importWatcher.result();
        setImporting(false);
        m_backupLocation = result.backupPath;
        emit backupLocationChanged();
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
        emit importFinished(result.success,
                            result.success ? QStringLiteral("Mod installed.") : result.error,
                            result.backupPath);
    });
    connect(&m_deleteWatcher, &QFutureWatcher<DeleteResult>::finished, this, [this] {
        const DeleteResult result = m_deleteWatcher.result();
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
    connect(&m_inspectionWatcher, &QFutureWatcher<InspectionResult>::finished, this, [this] {
        const InspectionResult result = m_inspectionWatcher.result();
        setInspecting(false);
        if (result.preview.value("error").toString().isEmpty()) {
            m_stagedPackage = result.stagedPath;
            m_packageStageRoot = result.stagedPath;
            m_packageRootFiles = result.files;
            m_selectedPackageFolder.clear();
            m_selectedLmlWrapper.clear();
            m_inspectedSourcePath = cleanPath(result.sourcePath);
            m_packageFiles = result.files;
        } else {
            m_staging.reset();
            m_stagedPackage.clear();
            m_packageStageRoot.clear();
            m_packageRootFiles.clear();
            m_selectedPackageFolder.clear();
            m_selectedLmlWrapper.clear();
            m_inspectedSourcePath.clear();
            m_packageFiles.clear();
        }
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
QString ModController::scannedAt() const { return m_scannedAt; }
QString ModController::gamePath() const { return m_gamePath; }
QString ModController::error() const { return m_error; }
bool ModController::scanning() const { return m_scanning; }
bool ModController::importing() const { return m_importing; }
bool ModController::inspecting() const { return m_inspecting; }
bool ModController::deleting() const { return m_deleting; }
QString ModController::backupLocation() const { return m_backupLocation; }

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
    m_importedMods.clear();
    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    const QString prefix = QStringLiteral("Mods/");
    if (settings.value(prefix + "gamePath").toString() == normalized) {
        const QVariantMap cache = readJsonMap(settings.value(prefix + "cache"));
        m_overrides = readJsonMap(settings.value(prefix + "overrides"));
        const auto imported =
            QJsonDocument::fromJson(settings.value(prefix + "imported").toString().toUtf8());
        m_importedMods = imported.array().toVariantList();
        if (cache.value("scanVersion").toInt() == 3) {
            m_scannedAt = cache.value("scannedAt").toString();
            m_baseMods = cache.value("mods").toList();
            m_mods = m_baseMods;
            m_files = cache.value("files").toList();
            applyImportedMetadata();
            applyOverrides();
        }
    }
    setError({});
    emit gamePathChanged();
    emit scanResultChanged();
}

bool ModController::hasSavedScan(const QString& path) const {
    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    const QVariantMap cache = readJsonMap(settings.value("Mods/cache"));
    return settings.value("Mods/gamePath").toString() == cleanPath(path) &&
           cache.value("scanVersion").toInt() == 3 && cache.contains("scannedAt") &&
           cache.contains("mods") && cache.contains("files");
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
    const QString targetPath = QDir::fromNativeSeparators(mod.value("path").toString());
    QStringList selectedFiles = associatedFiles;
    selectedFiles.removeDuplicates();
    setDeleting(true);
    m_deleteWatcher.setFuture(QtConcurrent::run([gamePath, type, targetPath, selectedFiles, mod,
                                                 key = modKey] {
        DeleteResult result;
        result.modKey = key;
        result.targetPath = targetPath;
        const QDir root(gamePath);
        if (!QFileInfo(gamePath).isDir()) {
            result.error = QStringLiteral("The selected game folder is unavailable.");
            return result;
        }
        if (type == QStringLiteral("Mixed")) {
            struct StagedTarget {
                QString type;
                QString originalPath;
                QString stagedPath;
            };
            const QVariantList components = mod.value("components").toList();
            if (components.size() < 2) {
                result.error = QStringLiteral("The mixed mod has no valid component list.");
                return result;
            }

            QStringList targetPaths;
            QStringList optionalPaths;
            QString lmlFolder;
            int asiCount = 0;
            int lmlCount = 0;
            for (const QVariant& item : components) {
                const QVariantMap component = item.toMap();
                const QString componentType = component.value("type").toString();
                const QString path = QDir::fromNativeSeparators(component.value("path").toString());
                if ((componentType != "ASI" && componentType != "LML") ||
                    !isSafeRelativePath(path) || targetPaths.contains(path)) {
                    result.error =
                        QStringLiteral("A mixed mod component has an invalid target path.");
                    return result;
                }
                if (componentType == "ASI" &&
                    (path.contains('/') ||
                     !(path.endsWith(".asi", Qt::CaseInsensitive) ||
                       path.endsWith(".asi.disabled", Qt::CaseInsensitive)))) {
                    result.error = QStringLiteral("The ASI component is not a root-level plugin.");
                    return result;
                }
                if (componentType == "ASI")
                    ++asiCount;
                if (componentType == "LML") {
                    const QStringList parts = path.split('/');
                    if (parts.size() != 2 ||
                        parts.constFirst().compare("lml", Qt::CaseInsensitive) != 0) {
                        result.error =
                            QStringLiteral("The LML component is not an immediate mod folder.");
                        return result;
                    }
                    lmlFolder = parts.constLast();
                    ++lmlCount;
                }
                if (containsSymlink(root, path)) {
                    result.error = QStringLiteral("A mod component contains a symbolic link.");
                    return result;
                }
                const QFileInfo info(root.filePath(path));
                if (!info.exists() || info.isSymLink() ||
                    (componentType == "ASI" && !info.isFile()) ||
                    (componentType == "LML" && !info.isDir())) {
                    result.error =
                        QStringLiteral("A mod component is missing or has the wrong file type.");
                    return result;
                }
                if (componentType == "LML" && containsSymlinkInTree(info.absoluteFilePath())) {
                    result.error =
                        QStringLiteral("The LML component contains a link or unsupported file.");
                    return result;
                }
                targetPaths.append(path);
            }
            if (asiCount == 0 || lmlCount != 1 || lmlFolder.isEmpty()) {
                result.error =
                    QStringLiteral("The mixed mod must include an ASI plugin and an LML folder.");
                return result;
            }

            const QString iniPath = QDir::fromNativeSeparators(mod.value("iniPath").toString());
            const QString logPath = QDir::fromNativeSeparators(mod.value("logPath").toString());
            for (const QString& path : selectedFiles) {
                if (path != iniPath && path != logPath) {
                    result.error =
                        QStringLiteral("A selected associated file does not belong to this mod.");
                    return result;
                }
                if (!isSafeRelativePath(path)) {
                    result.error = QStringLiteral("An associated file path is not safe to delete.");
                    return result;
                }
                const bool insideComponent = std::any_of(
                    targetPaths.cbegin(), targetPaths.cend(), [&path](const QString& target) {
                        return path == target || path.startsWith(target + QLatin1Char('/'));
                    });
                if (!insideComponent)
                    optionalPaths.append(path);
            }
            optionalPaths.removeDuplicates();
            for (const QString& path : std::as_const(optionalPaths)) {
                if (containsSymlink(root, path)) {
                    result.error =
                        QStringLiteral("An associated file path contains a symbolic link.");
                    return result;
                }
                const QFileInfo info(root.filePath(path));
                if (!info.exists() || !info.isFile() || info.isSymLink()) {
                    result.error =
                        QStringLiteral("An associated file is missing or is not a regular file.");
                    return result;
                }
            }

            QDomDocument updatedDocument;
            QByteArray originalXml;
            bool updateRegistration = false;
            const QString xmlPath = root.filePath("lml/mods.xml");
            QFile xmlFile(xmlPath);
            if (QFileInfo::exists(xmlPath)) {
                if (QFileInfo(xmlPath).isSymLink() || !xmlFile.open(QIODevice::ReadOnly)) {
                    result.error =
                        QStringLiteral("Could not read lml/mods.xml for the LML component.");
                    return result;
                }
                originalXml = xmlFile.readAll();
                xmlFile.close();
                const auto parsed = updatedDocument.setContent(
                    originalXml, QDomDocument::ParseOption::PreserveSpacingOnlyNodes);
                if (!parsed) {
                    result.error =
                        QStringLiteral("Could not parse lml/mods.xml: %1").arg(parsed.errorMessage);
                    return result;
                }
                QDomElement registration;
                int matches = 0;
                const QDomNodeList nodes = updatedDocument.elementsByTagName("Mod");
                for (int index = 0; index < nodes.size(); ++index) {
                    const QDomElement entry = nodes.at(index).toElement();
                    if (lmlFolderKey(entry.attribute("folder")) != lmlFolder.toCaseFolded())
                        continue;
                    registration = entry;
                    ++matches;
                }
                if (matches > 1) {
                    result.error = QStringLiteral(
                        "Duplicate LML registrations exist; rescan and resolve them first.");
                    return result;
                }
                if (matches == 1) {
                    registration.parentNode().removeChild(registration);
                    updateRegistration = true;
                }
            }

            for (const QString& path : std::as_const(optionalPaths)) {
                if (!QFile::remove(root.filePath(path))) {
                    result.error = QStringLiteral("Could not remove %1. Some selected files may "
                                                  "already have been deleted.")
                                       .arg(path);
                    result.changed = !result.removedFiles.isEmpty();
                    return result;
                }
                result.removedFiles.append(path);
                result.changed = true;
            }

            QList<StagedTarget> stagedTargets;
            for (const QVariant& item : components) {
                const QVariantMap component = item.toMap();
                const QString componentType = component.value("type").toString();
                const QString path = QDir::fromNativeSeparators(component.value("path").toString());
                const QFileInfo info(root.filePath(path));
                const QString stageName = QStringLiteral(".satchel-delete-") +
                                          QUuid::createUuid().toString(QUuid::WithoutBraces);
                const QString stagePath = componentType == "LML" ? root.filePath("lml/" + stageName)
                                                                 : root.filePath(stageName);
                const bool staged =
                    componentType == "LML"
                        ? QDir(root.filePath("lml")).rename(info.fileName(), stageName)
                        : QFile::rename(info.absoluteFilePath(), stagePath);
                if (!staged) {
                    for (auto it = stagedTargets.crbegin(); it != stagedTargets.crend(); ++it) {
                        const QFileInfo stagedInfo(root.filePath(it->stagedPath));
                        if (it->type == "LML")
                            QDir(root.filePath("lml"))
                                .rename(stagedInfo.fileName(),
                                        QFileInfo(it->originalPath).fileName());
                        else
                            QFile::rename(stagedInfo.absoluteFilePath(),
                                          root.filePath(it->originalPath));
                    }
                    result.error = QStringLiteral("Could not stage a mod component for deletion.");
                    return result;
                }
                stagedTargets.append(
                    {componentType, path,
                     QDir::fromNativeSeparators(root.relativeFilePath(stagePath))});
            }

            if (updateRegistration) {
                QSaveFile output(xmlPath);
                const QByteArray updatedXml = updatedDocument.toByteArray(2);
                if (!output.open(QIODevice::WriteOnly) ||
                    output.write(updatedXml) != updatedXml.size() || !output.commit()) {
                    bool restored = true;
                    for (auto it = stagedTargets.crbegin(); it != stagedTargets.crend(); ++it) {
                        const QFileInfo stagedInfo(root.filePath(it->stagedPath));
                        if (it->type == "LML")
                            restored &= QDir(root.filePath("lml"))
                                            .rename(stagedInfo.fileName(),
                                                    QFileInfo(it->originalPath).fileName());
                        else
                            restored &= QFile::rename(stagedInfo.absoluteFilePath(),
                                                      root.filePath(it->originalPath));
                    }
                    result.error =
                        restored
                            ? QStringLiteral("Could not update lml/mods.xml. Both mod components "
                                             "were restored.")
                            : QStringLiteral(
                                  "Could not update lml/mods.xml or restore both mod components.");
                    result.changed = !restored || !result.removedFiles.isEmpty();
                    result.targetRemoved = !restored;
                    return result;
                }
            }

            for (const StagedTarget& staged : std::as_const(stagedTargets)) {
                const QString stagedAbsolute = root.filePath(staged.stagedPath);
                const bool removed = staged.type == "LML" ? QDir(stagedAbsolute).removeRecursively()
                                                          : QFile::remove(stagedAbsolute);
                if (!removed) {
                    result.error =
                        QStringLiteral("Deletion was partial. A staged component remains at %1.")
                            .arg(staged.stagedPath);
                    result.changed = true;
                    result.targetRemoved = true;
                    break;
                }
                if (staged.type == "LML")
                    result.removedFolders.append(staged.originalPath);
                else
                    result.removedFiles.append(staged.originalPath);
                result.targetRemoved = true;
            }
            result.changed = true;
            result.success = result.error.isEmpty();
            return result;
        }
        if (!isSafeRelativePath(targetPath)) {
            result.error = QStringLiteral("The mod target path is not safe to delete.");
            return result;
        }
        const QString targetAbsolute = root.filePath(targetPath);
        if (containsSymlink(root, targetPath)) {
            result.error = QStringLiteral("The mod target contains a symbolic link.");
            return result;
        }

        QStringList optionalPaths;
        const QString iniPath = QDir::fromNativeSeparators(mod.value("iniPath").toString());
        const QString logPath = QDir::fromNativeSeparators(mod.value("logPath").toString());
        for (const QString& path : selectedFiles) {
            if (path != iniPath && path != logPath) {
                result.error =
                    QStringLiteral("A selected associated file does not belong to this mod.");
                return result;
            }
            if (!isSafeRelativePath(path)) {
                result.error = QStringLiteral("An associated file path is not safe to delete.");
                return result;
            }
            const bool insideTarget =
                type == QStringLiteral("LML") &&
                (path == targetPath || path.startsWith(targetPath + QLatin1Char('/')));
            if (path == targetPath || insideTarget)
                continue;
            optionalPaths.append(path);
        }

        QDomDocument updatedDocument;
        QByteArray originalXml;
        bool updateRegistration = false;
        QString xmlPath;
        QString folderName;
        if (type == QStringLiteral("ASI")) {
            if (targetPath.contains('/') ||
                !(targetPath.endsWith(QStringLiteral(".asi"), Qt::CaseInsensitive) ||
                  targetPath.endsWith(QStringLiteral(".asi.disabled"), Qt::CaseInsensitive))) {
                result.error = QStringLiteral("The ASI target is not a root-level plugin file.");
                return result;
            }
            const QFileInfo targetInfo(targetAbsolute);
            if (!targetInfo.exists() || !targetInfo.isFile() || targetInfo.isSymLink()) {
                result.error = QStringLiteral("The ASI file is missing or is not a regular file.");
                return result;
            }
        } else if (type == QStringLiteral("LML")) {
            const QStringList targetParts = targetPath.split('/');
            if (targetParts.size() != 2 ||
                targetParts.constFirst().compare(QStringLiteral("lml"), Qt::CaseInsensitive) != 0) {
                result.error = QStringLiteral("The LML target is not an immediate mod folder.");
                return result;
            }
            const QFileInfo lmlInfo(root.filePath(QStringLiteral("lml")));
            const QFileInfo targetInfo(targetAbsolute);
            if (!lmlInfo.isDir() || lmlInfo.isSymLink() || !targetInfo.isDir() ||
                targetInfo.isSymLink()) {
                result.error = QStringLiteral("The LML folder is missing or is a symbolic link.");
                return result;
            }
            if (containsSymlinkInTree(targetAbsolute)) {
                result.error =
                    QStringLiteral("The LML folder contains a link or unsupported file.");
                return result;
            }
            folderName = targetParts.constLast();
            xmlPath = root.filePath(QStringLiteral("lml/mods.xml"));
            const QFileInfo xmlInfo(xmlPath);
            if (xmlInfo.exists()) {
                if (!xmlInfo.isFile() || xmlInfo.isSymLink()) {
                    result.error = QStringLiteral("lml/mods.xml is not a regular file.");
                    return result;
                }
                QFile xmlFile(xmlPath);
                if (!xmlFile.open(QIODevice::ReadOnly)) {
                    result.error = QStringLiteral("Could not read lml/mods.xml: %1")
                                       .arg(xmlFile.errorString());
                    return result;
                }
                originalXml = xmlFile.readAll();
                xmlFile.close();
                const auto parsed = updatedDocument.setContent(
                    originalXml, QDomDocument::ParseOption::PreserveSpacingOnlyNodes);
                if (!parsed) {
                    result.error =
                        QStringLiteral("Could not parse lml/mods.xml: %1").arg(parsed.errorMessage);
                    return result;
                }
                QDomElement registration;
                int matches = 0;
                const QDomNodeList nodes = updatedDocument.elementsByTagName(QStringLiteral("Mod"));
                for (int index = 0; index < nodes.size(); ++index) {
                    const QDomElement item = nodes.at(index).toElement();
                    if (lmlFolderKey(item.attribute(QStringLiteral("folder"))) !=
                        folderName.toCaseFolded())
                        continue;
                    registration = item;
                    ++matches;
                }
                if (matches > 1) {
                    result.error = QStringLiteral(
                        "Duplicate LML registrations exist; rescan and resolve them first.");
                    return result;
                }
                if (matches == 1) {
                    registration.parentNode().removeChild(registration);
                    updateRegistration = true;
                }
            }
        } else {
            result.error = QStringLiteral("This mod type cannot be deleted.");
            return result;
        }

        for (const QString& path : std::as_const(optionalPaths)) {
            if (containsSymlink(root, path)) {
                result.error = QStringLiteral("An associated file path contains a symbolic link.");
                return result;
            }
            const QFileInfo info(root.filePath(path));
            if (!info.exists() || !info.isFile() || info.isSymLink()) {
                result.error =
                    QStringLiteral("An associated file is missing or is not a regular file.");
                return result;
            }
        }

        for (const QString& path : std::as_const(optionalPaths)) {
            if (!QFile::remove(root.filePath(path))) {
                result.error =
                    QStringLiteral(
                        "Could not remove %1. Some selected files may already have been deleted.")
                        .arg(path);
                result.changed = !result.removedFiles.isEmpty();
                return result;
            }
            result.removedFiles.append(path);
            result.changed = true;
        }

        if (type == QStringLiteral("ASI")) {
            if (!QFile::remove(targetAbsolute)) {
                result.error = QStringLiteral("Could not remove the ASI file. Some associated "
                                              "files may already have been deleted.");
                return result;
            }
            result.removedFiles.append(targetPath);
            result.targetRemoved = true;
        } else if (updateRegistration) {
            QDir lmlDirectory(root.filePath(QStringLiteral("lml")));
            const QString stagedFolder = QStringLiteral(".satchel-delete-") +
                                         QUuid::createUuid().toString(QUuid::WithoutBraces);
            if (!lmlDirectory.rename(folderName, stagedFolder)) {
                result.error = QStringLiteral("Could not stage the LML folder for deletion.");
                return result;
            }
            QSaveFile output(xmlPath);
            const QByteArray updatedXml = updatedDocument.toByteArray(2);
            if (!output.open(QIODevice::WriteOnly) ||
                output.write(updatedXml) != updatedXml.size() || !output.commit()) {
                const bool folderRestored = lmlDirectory.rename(stagedFolder, folderName);
                if (!folderRestored) {
                    result.targetRemoved = true;
                    result.removedFolders.append(targetPath);
                    result.changed = true;
                }
                result.error =
                    folderRestored
                        ? QStringLiteral(
                              "Could not update lml/mods.xml. The LML folder was restored.")
                        : QStringLiteral("Could not update lml/mods.xml or restore the LML folder. "
                                         "Check the hidden .satchel-delete folder.");
                return result;
            }
            const QString stagedPath = lmlDirectory.filePath(stagedFolder);
            if (!QDir(stagedPath).removeRecursively()) {
                QSaveFile restore(xmlPath);
                const bool xmlRestored = restore.open(QIODevice::WriteOnly) &&
                                         restore.write(originalXml) == originalXml.size() &&
                                         restore.commit();
                const bool folderRestored = lmlDirectory.rename(stagedFolder, folderName);
                // The folder is the mod target. A failed XML restoration is a
                // partial change, but it does not mean the folder was deleted.
                result.targetRemoved = !folderRestored;
                if (result.targetRemoved)
                    result.removedFolders.append(targetPath);
                result.error =
                    xmlRestored && folderRestored
                        ? QStringLiteral("Could not remove the LML folder. It was restored.")
                        : QStringLiteral("Deletion failed and could not be fully restored. Check "
                                         "the LML folder and mods.xml.");
                result.changed = !result.removedFiles.isEmpty() || result.targetRemoved ||
                                 !xmlRestored || !folderRestored;
                return result;
            }
            result.removedFolders.append(targetPath);
            result.targetRemoved = true;
        } else {
            if (!QDir(targetAbsolute).removeRecursively()) {
                result.targetRemoved = true;
                result.removedFolders.append(targetPath);
                result.error = QStringLiteral("Could not remove the LML folder. Some selected "
                                              "files may already have been deleted.");
                result.changed = true;
                return result;
            }
            result.removedFolders.append(targetPath);
            result.targetRemoved = true;
        }
        result.changed = true;
        result.success = true;
        return result;
    }));
    return true;
}

bool ModController::setModEnabled(const QString& modKey, bool enabled) {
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
    if (components.size() != 1) {
        setError(QStringLiteral("Choose an ASI or LML component to change its state."));
        return false;
    }
    return setModComponentEnabled(modKey, components.constFirst().toMap().value("key").toString(),
                                  enabled);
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
QVariantMap ModController::inspectPackage(const QString& sourcePath, const QString& target,
                                          const QString& modName) {
    if (m_importing || m_deleting || m_gamePath.isEmpty())
        return {
            {"error", QStringLiteral("Select a game folder and wait for current work to finish.")}};
    m_staging = std::make_unique<QTemporaryDir>();
    m_stagedPackage.clear();
    m_packageStageRoot.clear();
    m_packageRootFiles.clear();
    m_selectedPackageFolder.clear();
    m_selectedLmlWrapper.clear();
    m_inspectedSourcePath.clear();
    if (!m_staging->isValid())
        return {{"error", QStringLiteral("Could not create a temporary package folder.")}};
    const QFileInfo source(sourcePath);
    if (!source.exists() || source.isSymLink())
        return {
            {"error", QStringLiteral("The selected package is missing or is a symbolic link.")}};
    QStringList files;
    QString error;
    const QDir stage(m_staging->path());
    if (source.isDir()) {
        QDirIterator iterator(source.absoluteFilePath(), QDir::AllEntries | QDir::NoDotAndDotDot,
                              QDirIterator::Subdirectories);
        while (iterator.hasNext()) {
            const QString itemPath = iterator.next();
            const QFileInfo item(itemPath);
            const QString relative = QDir::fromNativeSeparators(
                QDir(source.absoluteFilePath()).relativeFilePath(itemPath));
            if (item.isSymLink() || (!item.isFile() && !item.isDir()))
                return {{"error", QStringLiteral(
                                      "The folder contains a symbolic link or unsupported file.")}};
            if (item.isDir())
                continue;
            if (!QDir().mkpath(QFileInfo(stage.filePath(relative)).absolutePath()) ||
                !QFile::copy(itemPath, stage.filePath(relative)))
                return {
                    {"error", QStringLiteral("Could not copy the selected folder into staging.")}};
            files.append(relative);
        }
    } else {
        const QString suffix = source.suffix().toCaseFolded();
        if (suffix != "zip" && suffix != "7z" && suffix != "rar")
            return {{"error", QStringLiteral("Choose a folder or a .zip, .7z, or .rar archive.")}};
        if (!ArchiveExtractor::extract(source.absoluteFilePath(), stage, files, error))
            return {{"error", error}};
    }
    if (files.isEmpty())
        return {{"error", QStringLiteral("The selected package contains no files.")}};
    m_stagedPackage = stage.absolutePath();
    m_packageStageRoot = m_stagedPackage;
    m_packageRootFiles = files;
    m_selectedPackageFolder.clear();
    m_selectedLmlWrapper.clear();
    m_inspectedSourcePath = cleanPath(source.absoluteFilePath());
    m_packageFiles = files;
    bool topAsi = false, topInstallXml = false;
    for (const QString& file : files) {
        const QString normalized = QDir::fromNativeSeparators(file);
        if (!normalized.contains('/')) {
            topAsi |= normalized.endsWith(".asi", Qt::CaseInsensitive);
            topInstallXml |= normalized.compare("install.xml", Qt::CaseInsensitive) == 0;
        }
    }
    const bool lmlRoot = packageHasLmlRoot(files);
    const bool lmlEvidence = topInstallXml || lmlRoot;
    const QString suggestion = suggestedPackageTarget(files, topAsi, lmlEvidence);
    const bool hasLmlRoot = packageHasLmlRoot(files);
    const QString lmlFolder = packageLmlFolder(files);
    QVariantList conflicts;
    if (target == "ASI" || target == "LML" || target == "MIXED") {
        const QString folderName = QFileInfo(modName.trimmed()).fileName();
        if (folderName.isEmpty() || folderName == "." || folderName == "..")
            return {{"error", QStringLiteral("Enter a valid mod name.")}};
        if (target == "MIXED" && packageLmlFolderCount(files) > 1)
            return {{"error", QStringLiteral("Choose which LML folder belongs in the mixed mod.")},
                    {"lmlFolders", packageLmlFolders(files)},
                    {"mixedLayout", true}};
        for (const QString& file : files) {
            const QString packagePath =
                target == "MIXED" ? packagePathForMixedTarget(file, folderName, lmlFolder)
                                  : packagePathForTarget(file, target, hasLmlRoot, lmlFolder);
            const QString dest = target == "LML"
                                     ? QStringLiteral("lml/") + folderName + "/" + packagePath
                                     : packagePath;
            if (QFileInfo::exists(QDir(m_gamePath).filePath(dest)))
                conflicts.append(dest);
        }
        if (target == "LML" || target == "MIXED") {
            if (QFileInfo(QDir(m_gamePath).filePath("lml/" + folderName)).exists())
                conflicts.append("lml/" + folderName + "/ (folder already exists)");
            if (QFileInfo::exists(QDir(m_gamePath).filePath("lml/mods.xml")))
                conflicts.append("lml/mods.xml (LML registration)");
        }
    }
    return {{"error", QString{}},
            {"suggestedTarget", suggestion},
            {"suggestedName", suggestedPackageName(files)},
            {"candidateFolders", packageFolders(files)},
            {"lmlFolders", packageLmlFolders(files)},
            {"mixedLayout", packageHasMixedLayout(files)},
            {"conflicts", conflicts},
            {"files", files},
            {"count", files.size()}};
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
    m_stagedPackage.clear();
    m_packageStageRoot.clear();
    m_packageRootFiles.clear();
    m_selectedPackageFolder.clear();
    m_selectedLmlWrapper.clear();
    m_inspectedSourcePath.clear();
    m_packageFiles.clear();
    m_staging = std::make_unique<QTemporaryDir>();
    if (!m_staging->isValid()) {
        emit packageInspected(
            {{"error", QStringLiteral("Could not create a temporary package folder.")}});
        return;
    }
    const QString stagePath = m_staging->path();
    setError({});
    setInspecting(true);
    m_inspectionWatcher.setFuture(QtConcurrent::run([path = sourcePath, stagePath] {
        InspectionResult result;
        result.sourcePath = QFileInfo(path).absoluteFilePath();
        const QFileInfo source(path);
        if (!source.exists() || source.isSymLink()) {
            result.preview = {
                {"error",
                 QStringLiteral("The selected package is missing or is a symbolic link.")}};
            return result;
        }
        const QDir stage(stagePath);
        QString error;
        if (source.isDir()) {
            QDirIterator iterator(source.absoluteFilePath(),
                                  QDir::AllEntries | QDir::NoDotAndDotDot,
                                  QDirIterator::Subdirectories);
            while (iterator.hasNext()) {
                const QString itemPath = iterator.next();
                const QFileInfo item(itemPath);
                const QString relative = QDir::fromNativeSeparators(
                    QDir(source.absoluteFilePath()).relativeFilePath(itemPath));
                if (item.isSymLink() || (!item.isFile() && !item.isDir())) {
                    result.preview = {
                        {"error", QStringLiteral(
                                      "The folder contains a symbolic link or unsupported file.")}};
                    return result;
                }
                if (item.isDir())
                    continue;
                if (!QDir().mkpath(QFileInfo(stage.filePath(relative)).absolutePath()) ||
                    !QFile::copy(itemPath, stage.filePath(relative))) {
                    result.preview = {
                        {"error",
                         QStringLiteral("Could not copy the selected folder into staging.")}};
                    return result;
                }
                result.files.append(relative);
            }
        } else {
            const QString suffix = source.suffix().toCaseFolded();
            if (suffix != "zip" && suffix != "7z" && suffix != "rar") {
                result.preview = {
                    {"error", QStringLiteral("Choose a folder or a .zip, .7z, or .rar archive.")}};
                return result;
            }
            if (!ArchiveExtractor::extract(source.absoluteFilePath(), stage, result.files, error)) {
                result.preview = {{"error", error}};
                return result;
            }
        }
        if (result.files.isEmpty()) {
            result.preview = {{"error", QStringLiteral("The selected package contains no files.")}};
            return result;
        }
        bool topAsi = false;
        bool topInstallXml = false;
        for (const QString& file : result.files) {
            if (!file.contains('/')) {
                topAsi |= file.endsWith(".asi", Qt::CaseInsensitive);
                topInstallXml |= file.compare("install.xml", Qt::CaseInsensitive) == 0;
            }
        }
        const bool lmlRoot = packageHasLmlRoot(result.files);
        const bool lmlEvidence = topInstallXml || lmlRoot;
        const QString suggestion = suggestedPackageTarget(result.files, topAsi, lmlEvidence);
        result.stagedPath = stage.absolutePath();
        result.preview = {{"error", QString{}},
                          {"suggestedTarget", suggestion},
                          {"suggestedName", suggestedPackageName(result.files)},
                          {"candidateFolders", packageFolders(result.files)},
                          {"lmlFolders", packageLmlFolders(result.files)},
                          {"mixedLayout", packageHasMixedLayout(result.files)},
                          {"files", result.files},
                          {"count", result.files.size()}};
        return result;
    }));
}

// QML supplies the source path and the folder selected inside that source.
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QVariantMap ModController::inspectPackageFolder(const QString& sourcePath,
                                                const QString& relativeFolder) {
    if (m_inspecting || m_importing || m_deleting || m_staging == nullptr ||
        !m_staging->isValid() || m_packageStageRoot.isEmpty() ||
        cleanPath(QFileInfo(sourcePath).absoluteFilePath()) != m_inspectedSourcePath)
        return {{"error", QStringLiteral("Inspect the archive again before choosing a folder.")}};

    QStringList selectedFiles;
    QString selectedStage = m_packageStageRoot;
    if (relativeFolder.isEmpty()) {
        selectedFiles = m_packageRootFiles;
        m_selectedPackageFolder.clear();
        m_selectedLmlWrapper.clear();
    } else {
        if (!isSafeRelativePath(relativeFolder) ||
            !packageFolders(m_packageRootFiles).contains(relativeFolder))
            return {{"error", QStringLiteral("Choose a folder inside the inspected archive.")}};
        const QString prefix = relativeFolder + QLatin1Char('/');
        for (const QString& file : m_packageRootFiles) {
            if (file.startsWith(prefix))
                selectedFiles.append(file.mid(prefix.size()));
        }
        if (selectedFiles.isEmpty())
            return {{"error", QStringLiteral("The selected folder contains no files.")}};
        selectedStage = QDir(m_packageStageRoot).filePath(relativeFolder);
        m_selectedPackageFolder = relativeFolder;
        m_selectedLmlWrapper.clear();
        if (QFileInfo(relativeFolder)
                .fileName()
                .compare(QStringLiteral("lml"), Qt::CaseInsensitive) == 0)
            m_selectedLmlWrapper = firstPackageFolder(selectedFiles);
    }

    m_stagedPackage = selectedStage;
    m_packageFiles = selectedFiles;
    bool topAsi = false;
    bool topInstallXml = false;
    for (const QString& file : selectedFiles) {
        if (file.contains('/'))
            continue;
        topAsi |= file.endsWith(QStringLiteral(".asi"), Qt::CaseInsensitive);
        topInstallXml |= file.compare(QStringLiteral("install.xml"), Qt::CaseInsensitive) == 0;
    }
    const bool lmlRoot = packageHasLmlRoot(selectedFiles);
    const bool selectedFromLml = !lmlFolderNameInPath(m_selectedPackageFolder).isEmpty() ||
                                 QFileInfo(m_selectedPackageFolder)
                                         .fileName()
                                         .compare(QStringLiteral("lml"), Qt::CaseInsensitive) == 0;
    const bool lmlEvidence = topInstallXml || lmlRoot || selectedFromLml;
    const QString suggestion = suggestedPackageTarget(selectedFiles, topAsi, lmlEvidence);
    QString name = suggestedPackageName(selectedFiles);
    if (name.isEmpty())
        name = lmlFolderNameInPath(m_selectedPackageFolder);
    if (name.isEmpty())
        name = m_selectedLmlWrapper;
    return {{"error", QString{}},
            {"suggestedTarget", suggestion},
            {"suggestedName", name},
            {"candidateFolders", packageFolders(m_packageRootFiles)},
            {"lmlFolders", packageLmlFolders(selectedFiles)},
            {"mixedLayout", packageHasMixedLayout(selectedFiles)},
            {"selectedFolder", m_selectedPackageFolder},
            {"files", selectedFiles},
            {"count", selectedFiles.size()}};
}

bool ModController::selectPackageLmlFolder(const QString& sourcePath, const QString& folderName) {
    if (m_importing || m_deleting || m_staging == nullptr || !m_staging->isValid() ||
        cleanPath(QFileInfo(sourcePath).absoluteFilePath()) != m_inspectedSourcePath ||
        !packageLmlFolders(m_packageFiles).contains(folderName, Qt::CaseInsensitive))
        return false;
    m_selectedLmlWrapper = folderName;
    return true;
}

// QML supplies an installation target and a display name.
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QVariantMap ModController::previewTarget(const QString& target, const QString& modName) const {
    if (m_stagedPackage.isEmpty() || (target != "ASI" && target != "LML" && target != "MIXED"))
        return {{"error", QStringLiteral("Select a valid installation target first.")}};
    if (target == "MIXED" && !packageHasMixedLayout(m_packageFiles))
        return {{"error", QStringLiteral("Choose the package folder that contains both a "
                                         "root-level ASI file and an lml/ folder.")},
                {"candidateFolders", packageFolders(m_packageRootFiles)},
                {"lmlFolders", packageLmlFolders(m_packageFiles)},
                {"mixedLayout", false},
                {"selectedFolder", m_selectedPackageFolder},
                {"conflicts", QVariantList{}},
                {"files", m_packageFiles}};
    const QString folderName = QFileInfo(modName.trimmed()).fileName();
    if (folderName.isEmpty() || folderName == "." || folderName == "..")
        return {{"error", QStringLiteral("Enter a valid mod name.")}};
    QVariantList conflicts;
    const bool hasLmlRoot = packageHasLmlRoot(m_packageFiles);
    QString lmlFolder = m_selectedLmlWrapper;
    if (lmlFolder.isEmpty())
        lmlFolder = packageLmlFolder(m_packageFiles);
    if (target == "MIXED" && packageLmlFolderCount(m_packageFiles) > 1 && lmlFolder.isEmpty())
        return {{"error", QStringLiteral("Choose which LML folder belongs in the mixed mod.")},
                {"lmlFolders", packageLmlFolders(m_packageFiles)},
                {"mixedLayout", true},
                {"conflicts", QVariantList{}},
                {"candidateFolders", packageFolders(m_packageRootFiles)}};
    for (const QString& file : m_packageFiles) {
        const QString packagePath = target == "MIXED"
                                        ? packagePathForMixedTarget(file, folderName, lmlFolder)
                                        : packagePathForTarget(file, target, hasLmlRoot, lmlFolder);
        const QString destination =
            target == "LML" ? "lml/" + folderName + "/" + packagePath : packagePath;
        if (QFileInfo::exists(QDir(m_gamePath).filePath(destination)))
            conflicts.append(destination);
    }
    if (target == "LML" || target == "MIXED") {
        if (QFileInfo(QDir(m_gamePath).filePath("lml/" + folderName)).exists())
            conflicts.append("lml/" + folderName + "/ (folder already exists)");
        if (QFileInfo::exists(QDir(m_gamePath).filePath("lml/mods.xml")))
            conflicts.append("lml/mods.xml (LML registration)");
    }
    return {{"error", QString{}},
            {"suggestedTarget", QString{}},
            {"suggestedName", suggestedPackageName(m_packageFiles)},
            {"candidateFolders", packageFolders(m_packageRootFiles)},
            {"lmlFolders", packageLmlFolders(m_packageFiles)},
            {"mixedLayout", packageHasMixedLayout(m_packageFiles)},
            {"selectedFolder", m_selectedPackageFolder},
            {"conflicts", conflicts},
            {"files", m_packageFiles},
            {"count", m_packageFiles.size()}};
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
void ModController::importPackage(const QString& sourcePath, const QString& target,
                                  const QString& modName) {
    if (m_importing || m_deleting || m_stagedPackage.isEmpty() ||
        cleanPath(QFileInfo(sourcePath).absoluteFilePath()) != m_inspectedSourcePath ||
        (target != "ASI" && target != "LML" && target != "MIXED") ||
        (target == "MIXED" &&
         (!packageHasMixedLayout(m_packageFiles) ||
          (packageLmlFolderCount(m_packageFiles) > 1 && m_selectedLmlWrapper.isEmpty())))) {
        const QString message =
            QStringLiteral("Preview a valid package and choose an installation target first.");
        setError(message);
        emit importFinished(false, message, {});
        return;
    }
    const QString gamePath = m_gamePath;
    const QString staged = m_stagedPackage;
    const bool hasLmlRoot = packageHasLmlRoot(m_packageFiles);
    QString lmlFolder = m_selectedLmlWrapper;
    if (lmlFolder.isEmpty())
        lmlFolder = packageLmlFolder(m_packageFiles);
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
    const QStringList packageFiles = m_packageFiles;
    m_importWatcher.setFuture(QtConcurrent::run([gamePath, staged, target, name, backup, hasLmlRoot,
                                                 lmlFolder, packageFiles] {
        ImportResult result;
        const QDir source(staged);
        QDirIterator iterator(staged, QDir::Files | QDir::NoDotAndDotDot,
                              QDirIterator::Subdirectories);
        InstallPlan plan;
        QVariantList members;
        while (iterator.hasNext()) {
            const QString file = iterator.next();
            const QString packageRelative = source.relativeFilePath(file);
            const QString relative =
                target == "MIXED"
                    ? packagePathForMixedTarget(packageRelative, name, lmlFolder)
                    : packagePathForTarget(packageRelative, target, hasLmlRoot, lmlFolder);
            const QString destination = target == "LML" ? "lml/" + name + "/" + relative : relative;
            plan.append({file, destination});
            members.append(destination);
        }
        if (plan.isEmpty()) {
            result.error = "The package contains no installable files.";
            return result;
        }
        if (target == "LML" || target == "MIXED") {
            const QString xml = QDir(gamePath).filePath("lml/mods.xml");
            QFile input(xml);
            if (!QFileInfo(QDir(gamePath).filePath("lml")).isDir() ||
                !input.open(QIODevice::ReadOnly)) {
                result.error =
                    "LML imports require an installed LML folder with a readable lml/mods.xml.";
                return result;
            }
            QDomDocument document;
            const auto parsed =
                document.setContent(&input, QDomDocument::ParseOption::PreserveSpacingOnlyNodes);
            input.close();
            if (!parsed) {
                result.error = "Could not parse lml/mods.xml.";
                return result;
            }
            const QString folderKey = name.toCaseFolded();
            const QDomNodeList mods = document.elementsByTagName("Mod");
            for (int index = 0; index < mods.size(); ++index) {
                if (lmlFolderKey(mods.at(index).toElement().attribute("folder")) == folderKey) {
                    result.error = "An LML entry with this folder name already exists.";
                    return result;
                }
            }
            QDomElement entry = document.createElement("Mod");
            entry.setAttribute("folder", name);
            QDomElement enabled = document.createElement("Enabled");
            enabled.appendChild(document.createTextNode("true"));
            entry.appendChild(enabled);
            document.documentElement().appendChild(entry);
            QTemporaryDir registrationStaging;
            if (!registrationStaging.isValid()) {
                result.error = "Could not prepare a temporary folder for LML registration.";
                return result;
            }
            const QString stagedXml = QDir(registrationStaging.path()).filePath("mods.xml");
            QFile output(stagedXml);
            if (!output.open(QIODevice::WriteOnly) || output.write(document.toByteArray(2)) < 0) {
                result.error = "Could not prepare the LML registration.";
                return result;
            }
            output.close();
            plan.append({stagedXml, "lml/mods.xml"});
            const auto applied = FileTransaction::apply(QDir(gamePath), plan, backup);
            result.backupPath = applied.backupPath;
            if (!applied.success) {
                result.error = applied.error;
                return result;
            }
        } else {
            const auto applied = FileTransaction::apply(QDir(gamePath), plan, backup);
            result.backupPath = applied.backupPath;
            if (!applied.success) {
                result.error = applied.error;
                return result;
            }
        }
        QString firstPath = members.constFirst().toString();
        if (target == "ASI" || target == "MIXED") {
            for (const QVariant& item : members) {
                const QString candidate = item.toString();
                if (candidate.endsWith(".asi", Qt::CaseInsensitive) && !candidate.contains('/')) {
                    firstPath = candidate;
                    break;
                }
            }
        }
        QString identity = target == "LML" ? "lml/" + name : firstPath;
        QVariantList components;
        if (target == "MIXED") {
            QStringList componentKeys;
            for (const QVariant& item : members) {
                const QString path = item.toString();
                if (!path.endsWith(".asi", Qt::CaseInsensitive) || path.contains('/'))
                    continue;
                const QString componentKey = "ASI:" + path.toCaseFolded();
                componentKeys.append(componentKey);
                components.append(QVariantMap{{"key", componentKey},
                                              {"type", "ASI"},
                                              {"path", path},
                                              {"enabled", true},
                                              {"state", "enabled"},
                                              {"canToggle", true},
                                              {"toggleHint", QString{}}});
            }
            const QString lmlPath = "lml/" + name;
            const QString lmlKey = "LML:" + lmlPath.toCaseFolded();
            componentKeys.append(lmlKey);
            components.append(QVariantMap{{"key", lmlKey},
                                          {"type", "LML"},
                                          {"path", lmlPath},
                                          {"enabled", true},
                                          {"state", "enabled"},
                                          {"canToggle", true},
                                          {"toggleHint", QString{}}});
            componentKeys.sort(Qt::CaseInsensitive);
            identity = componentKeys.join(QLatin1Char('|'));
        } else {
            const QString componentKey = target + ":" + identity.toCaseFolded();
            components.append(QVariantMap{{"key", componentKey},
                                          {"type", target},
                                          {"path", target == "ASI" ? firstPath : identity},
                                          {"enabled", true},
                                          {"state", "enabled"},
                                          {"canToggle", true},
                                          {"toggleHint", QString{}}});
        }
        const QString key =
            (target == "MIXED" ? QStringLiteral("MIXED:") : target + QLatin1Char(':')) +
            (target == "MIXED" ? identity : identity.toCaseFolded());
        const QString modType = target == "MIXED" ? QStringLiteral("Mixed") : target;
        QString ini, log;
        for (const QVariant& item : members) {
            const QString path = item.toString();
            const QString suffix = QFileInfo(path).suffix().toCaseFolded();
            if (suffix == "ini" && ini.isEmpty())
                ini = path;
            if (suffix == "log" && log.isEmpty())
                log = path;
        }
        result.mod = {
            {"key", key},
            {"name", name},
            {"stem", name},
            {"type", modType},
            {"path", target == "MIXED"
                         ? QStringLiteral("ASI · %1  |  LML · lml/%2").arg(firstPath, name)
                     : target == "ASI" ? firstPath
                                       : identity},
            {"components", components},
            {"members", members},
            {"iniPath", ini},
            {"logPath", log},
            {"ini", !ini.isEmpty()},
            {"log", !log.isEmpty()},
            {"enabled", true},
            {"state", "enabled"},
            {"canToggle", target != "MIXED"},
            {"toggleHint", QString{}}};
        result.success = true;
        return result;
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
    for (const QVariant& importedValue : std::as_const(m_importedMods)) {
        QVariantMap imported = importedValue.toMap();
        imported.insert("imported", true);
        const QString key = imported.value("key").toString();
        const QVariantList importedComponents = imported.value("components").toList();
        if (!importedComponents.isEmpty()) {
            QSet<QString> componentKeys;
            for (const QVariant& component : importedComponents)
                componentKeys.insert(component.toMap().value("key").toString());

            for (auto it = m_baseMods.begin(); it != m_baseMods.end();) {
                const QVariantMap base = it->toMap();
                bool overlaps = base.value("key").toString() == key;
                for (const QVariant& component : base.value("components").toList())
                    overlaps |= componentKeys.contains(component.toMap().value("key").toString());
                if (!overlaps) {
                    ++it;
                    continue;
                }

                QVariantMap currentByKey;
                for (const QVariant& component : base.value("components").toList()) {
                    const QVariantMap part = component.toMap();
                    currentByKey.insert(part.value("key").toString(), part);
                }
                QVariantList mergedComponents;
                for (const QVariant& component : importedComponents) {
                    QVariantMap part = component.toMap();
                    const QVariantMap current =
                        currentByKey.value(part.value("key").toString()).toMap();
                    if (!current.isEmpty()) {
                        part.insert("path", current.value("path"));
                        part.insert("enabled", current.value("enabled"));
                        part.insert("state", current.value("state"));
                        part.insert("canToggle", current.value("canToggle"));
                        part.insert("toggleHint", current.value("toggleHint"));
                    }
                    mergedComponents.append(part);
                }
                imported.insert("components", mergedComponents);
                if (mergedComponents.size() == 1) {
                    const QVariantMap component = mergedComponents.constFirst().toMap();
                    for (const QString& field :
                         {QStringLiteral("path"), QStringLiteral("enabled"),
                          QStringLiteral("state"), QStringLiteral("canToggle"),
                          QStringLiteral("toggleHint")})
                        imported.insert(field, component.value(field));
                }
                it = m_baseMods.erase(it);
            }
            m_baseMods.append(imported);
            if (importedComponents.size() > 1) {
                refreshMixedAggregate(imported);
                m_baseMods.last() = imported;
            }
        } else {
            bool replaced = false;
            for (QVariant& value : m_baseMods) {
                if (value.toMap().value("key").toString() == key) {
                    value = imported;
                    replaced = true;
                    break;
                }
            }
            if (!replaced)
                m_baseMods.append(imported);
        }
        for (const QVariant& member : imported.value("members").toList()) {
            const QString path = member.toString();
            const QString kind = QFileInfo(path).suffix().toCaseFolded();
            if (kind != "ini" && kind != "log")
                continue;
            const bool found =
                std::any_of(m_files.cbegin(), m_files.cend(), [&path](const QVariant& f) {
                    return f.toMap().value("path").toString() == path;
                });
            if (!found)
                m_files.append(QVariantMap{{"path", path}, {"kind", kind}});
        }
    }
}

void ModController::applyOverrides() {
    m_mods = m_baseMods;
    QSet<QString> availableFiles;
    for (const QVariant& candidate : std::as_const(m_files))
        availableFiles.insert(candidate.toMap().value("path").toString());
    for (QVariant& modValue : m_mods) {
        QVariantMap mod = modValue.toMap();
        if (mod.value("components").toList().isEmpty() &&
            (mod.value("type").toString() == "ASI" || mod.value("type").toString() == "LML")) {
            mod.insert("components",
                       QVariantList{QVariantMap{{"key", mod.value("key")},
                                                {"type", mod.value("type")},
                                                {"path", mod.value("path")},
                                                {"enabled", mod.value("enabled")},
                                                {"state", mod.value("state")},
                                                {"canToggle", mod.value("canToggle")},
                                                {"toggleHint", mod.value("toggleHint")}}});
        }
        const QVariantMap override = m_overrides.value(mod.value("key").toString()).toMap();
        const QString customName = override.value("name").toString().trimmed();
        mod.insert("customName", !customName.isEmpty());
        if (!customName.isEmpty())
            mod.insert("name", customName);
        for (const QString& kind : {QStringLiteral("ini"), QStringLiteral("log")}) {
            const QString chosen = override.value(kind).toString();
            if (!chosen.isEmpty() && availableFiles.contains(chosen)) {
                mod.insert(kind + "Path", chosen);
                mod.insert(kind + "Source", "manual");
            } else {
                const QString path = mod.value(kind + "Path").toString();
                int matchingMembers = 0;
                bool pathInPackage = false;
                for (const QVariant& member : mod.value("members").toList()) {
                    const QString memberPath = member.toString();
                    if (QFileInfo(memberPath).suffix().compare(kind, Qt::CaseInsensitive) == 0) {
                        ++matchingMembers;
                        pathInPackage |= memberPath == path;
                    }
                }
                mod.insert(kind + "Source",
                           path.isEmpty() ? QString{}
                           : mod.value("imported").toBool() && matchingMembers == 1 && pathInPackage
                               ? QStringLiteral("package")
                               : QStringLiteral("inferred"));
            }
            mod.insert(kind, !mod.value(kind + "Path").toString().isEmpty());
        }
        modValue = mod;
    }
}

void ModController::saveCache() {
    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    const QVariantMap cache{
        {"scanVersion", 3}, {"scannedAt", m_scannedAt}, {"mods", m_baseMods}, {"files", m_files}};
    settings.setValue("Mods/gamePath", m_gamePath);
    settings.setValue("Mods/cache", QString::fromUtf8(QJsonDocument::fromVariant(cache).toJson(
                                        QJsonDocument::Compact)));
    settings.setValue(
        "Mods/overrides",
        QString::fromUtf8(QJsonDocument::fromVariant(m_overrides).toJson(QJsonDocument::Compact)));
    settings.setValue(
        "Mods/imported",
        QString::fromUtf8(
            QJsonDocument::fromVariant(m_importedMods).toJson(QJsonDocument::Compact)));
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
