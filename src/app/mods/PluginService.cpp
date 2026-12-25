#include "PluginService.h"

#include "ModComponents.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QUuid>
#include <algorithm>
#include <utility>

namespace {
bool isSafeRelativePath(const QString& path) {
    const QString normalized = QDir::fromNativeSeparators(path);
    const QString clean = QDir::fromNativeSeparators(QDir::cleanPath(normalized));
    return !normalized.isEmpty() && !QDir::isAbsolutePath(normalized) && clean == normalized &&
           clean != "." && clean != ".." && !clean.startsWith(QStringLiteral("../"));
}

bool isSafeDestination(const QString& path, bool allowCurrentDirectory) {
    const QString normalized = QDir::fromNativeSeparators(path.trimmed());
    if (allowCurrentDirectory && normalized == QStringLiteral("."))
        return true;
    return isSafeRelativePath(normalized);
}

bool containsSymlink(const QDir& root, const QString& relativePath) {
    QString currentPath = root.absolutePath();
    const QStringList parts =
        QDir::fromNativeSeparators(relativePath).split('/', Qt::SkipEmptyParts);
    if (parts.isEmpty())
        return true;
    for (const QString& part : parts) {
        currentPath = QDir(currentPath).filePath(part);
        if (QFileInfo(currentPath).isSymLink())
            return true;
    }
    return false;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool copyDirectory(const QString& source, const QString& destination) {
    const QDir sourceDir(source);
    if (!sourceDir.exists())
        return true;
    if (!QDir().mkpath(destination))
        return false;
    const QFileInfoList entries = sourceDir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot |
                                                          QDir::Hidden | QDir::System);
    for (const QFileInfo& entry : entries) {
        if (entry.isSymLink())
            return false;
        const QString targetPath = QDir(destination).filePath(entry.fileName());
        if (entry.isDir()) {
            if (!copyDirectory(entry.absoluteFilePath(), targetPath))
                return false;
        } else if (entry.isFile()) {
            if (QFileInfo::exists(targetPath) && !QFile::remove(targetPath))
                return false;
            if (!QFile::copy(entry.absoluteFilePath(), targetPath))
                return false;
        }
    }
    return true;
}

QString targetHash(const QString& key) {
    return QString::fromLatin1(
        QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha1).toHex());
}

QVariantMap findMod(const QVariantList& mods, const QString& key) {
    for (const QVariant& value : mods) {
        const QVariantMap mod = value.toMap();
        if (mod.value("key").toString() == key)
            return mod;
    }
    return {};
}

void markOutdated(QVariantMap& plugin) {
    QVariantMap applied = plugin.value("pluginApplied").toMap();
    for (auto it = applied.begin(); it != applied.end(); ++it) {
        QVariantMap record = it.value().toMap();
        record.insert("status", QStringLiteral("outdated"));
        it.value() = record;
    }
    plugin.insert("pluginApplied", applied);
}

struct MappingPlan {
    QString source;
    QString destination;
};

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool expandMapping(const QVariantMap& plugin, const QVariantMap& mapping, const QString& source,
                   const QString& destination, QVector<MappingPlan>& plan, QString& error) {
    const QString sourceKind = mapping.value("kind").toString();
    const QStringList members = plugin.value("members").toStringList();
    const bool folder = sourceKind == "folder";
    const QString normalizedDestination =
        QDir::fromNativeSeparators(destination.trimmed()).isEmpty()
            ? QString{}
            : QDir::cleanPath(QDir::fromNativeSeparators(destination.trimmed()));
    if (!isSafeDestination(normalizedDestination, folder)) {
        error = QStringLiteral("Enter a safe path relative to the target mod.");
        return false;
    }
    if (!folder) {
        if (!members.contains(source)) {
            error = QStringLiteral("The mapped source file is no longer in this plugin.");
            return false;
        }
        if (normalizedDestination == QStringLiteral(".") ||
            normalizedDestination.endsWith(QLatin1Char('/'))) {
            error = QStringLiteral("A file mapping needs a destination file path.");
            return false;
        }
        plan.append({source, normalizedDestination});
        return true;
    }

    const QString prefix = source + QLatin1Char('/');
    bool matched = false;
    for (const QString& member : members) {
        if (!member.startsWith(prefix))
            continue;
        matched = true;
        const QString relative = member.mid(prefix.size());
        const QString mappedDestination = normalizedDestination == QStringLiteral(".")
                                              ? relative
                                              : normalizedDestination + QLatin1Char('/') + relative;
        if (!isSafeRelativePath(mappedDestination)) {
            error = QStringLiteral("The folder mapping resolves to an unsafe destination path.");
            return false;
        }
        plan.append({member, mappedDestination});
    }
    if (!matched) {
        error = QStringLiteral("The mapped source folder is no longer in this plugin.");
        return false;
    }
    return true;
}

bool buildPlan(const QVariantMap& plugin, const QString& targetRootPath, QVector<MappingPlan>& plan,
               QString& error) {
    plan.clear();
    const QString payloadRoot = QDir(plugin.value("payloadPath").toString()).absolutePath();
    if (payloadRoot.isEmpty() || !QFileInfo(payloadRoot).isDir() ||
        QFileInfo(payloadRoot).isSymLink()) {
        error = QStringLiteral("The plugin source files are missing from Satchel's library.");
        return false;
    }
    QSet<QString> destinations;
    for (const QVariant& value : plugin.value("pluginMappings").toList()) {
        const QVariantMap mapping = value.toMap();
        const QString source = mapping.value("source").toString();
        if (!isSafeRelativePath(source)) {
            error = QStringLiteral("A mapping has an invalid source path.");
            return false;
        }
        QVector<MappingPlan> expanded;
        if (!expandMapping(plugin, mapping, source, mapping.value("destination").toString(),
                           expanded, error))
            return false;
        for (const MappingPlan& entry : expanded) {
            const QString folded = entry.destination.toCaseFolded();
            if (destinations.contains(folded)) {
                error = QStringLiteral("Two mappings write to the same destination: %1")
                            .arg(entry.destination);
                return false;
            }
            destinations.insert(folded);
            const QFileInfo sourceInfo(QDir(payloadRoot).filePath(entry.source));
            const QString canonicalPayloadRoot =
                QDir::fromNativeSeparators(QFileInfo(payloadRoot).canonicalFilePath());
            if (!sourceInfo.isFile() || sourceInfo.isSymLink() ||
                !QDir::fromNativeSeparators(sourceInfo.canonicalFilePath())
                     .startsWith(canonicalPayloadRoot + '/')) {
                error = QStringLiteral("A mapped source file is missing or unsafe: %1")
                            .arg(entry.source);
                return false;
            }
            if (!isSafeRelativePath(entry.destination)) {
                error = QStringLiteral("A mapping resolves to an unsafe destination path.");
                return false;
            }
        }
        plan += expanded;
    }
    if (plan.isEmpty()) {
        error = QStringLiteral("Add at least one mapping before applying this plugin.");
        return false;
    }
    Q_UNUSED(targetRootPath);
    return true;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool revertInternal(QVariantMap& plugin, const QString& targetRootAbsolute,
                    const QString& targetKey, const QVariantMap& appliedRecord, QString& error) {
    const QDir targetRoot(targetRootAbsolute);
    const QDir pluginRoot(plugin.value("pluginRoot").toString());
    const QVariantList entries = appliedRecord.value("entries").toList();
    for (auto it = entries.crbegin(); it != entries.crend(); ++it) {
        const QVariantMap entry = it->toMap();
        const QString relative = entry.value("destination").toString();
        if (!isSafeRelativePath(relative)) {
            error = QStringLiteral("A recorded plugin change has an unsafe path.");
            return false;
        }
        if (containsSymlink(targetRoot, relative)) {
            error = QStringLiteral("A target path now contains a symbolic link: %1").arg(relative);
            return false;
        }
        const QString destinationPath = targetRoot.filePath(relative);
        const QString action = entry.value("action").toString();
        if (action == QStringLiteral("added")) {
            const QFileInfo info(destinationPath);
            if (info.exists()) {
                if (!info.isFile() || !QFile::remove(destinationPath)) {
                    error = QStringLiteral("Could not remove %1 while reverting this plugin.")
                                .arg(relative);
                    return false;
                }
            }
            QDir parent = QFileInfo(destinationPath).dir();
            const QString targetRootPath = QDir::fromNativeSeparators(targetRoot.absolutePath());
            while (QDir::fromNativeSeparators(parent.absolutePath())
                       .startsWith(targetRootPath + '/') &&
                   QDir::fromNativeSeparators(parent.absolutePath()) != targetRootPath &&
                   parent.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden)
                       .isEmpty()) {
                const QString parentPath = parent.absolutePath();
                if (!QDir().rmdir(parentPath))
                    break;
                parent = QFileInfo(parentPath).dir();
            }
        } else if (action == QStringLiteral("replaced")) {
            const QString backupRelative = entry.value("backup").toString();
            if (!isSafeRelativePath(backupRelative)) {
                error = QStringLiteral("A plugin backup path is unsafe.");
                return false;
            }
            const QString backupPath = pluginRoot.filePath(backupRelative);
            if (!QFileInfo(backupPath).isFile() || QFileInfo(backupPath).isSymLink()) {
                error = QStringLiteral("The backup for %1 is missing; restore it manually.")
                            .arg(relative);
                return false;
            }
            if (!QDir().mkpath(QFileInfo(destinationPath).absolutePath())) {
                error = QStringLiteral("Could not recreate the folder for %1.").arg(relative);
                return false;
            }
            if (QFileInfo::exists(destinationPath) && !QFile::remove(destinationPath)) {
                error = QStringLiteral("Could not restore %1 from backup.").arg(relative);
                return false;
            }
            if (!QFile::copy(backupPath, destinationPath)) {
                error = QStringLiteral("Could not restore %1 from backup.").arg(relative);
                return false;
            }
        } else {
            error = QStringLiteral("A recorded plugin change has an unknown action.");
            return false;
        }
    }
    if (QFileInfo(targetRootAbsolute).isDir()) {
        const QString probe = QStringLiteral(".satchel-plugin-probe-") +
                              QUuid::createUuid().toString(QUuid::WithoutBraces);
        if (!targetRoot.exists(probe)) {
            const QString backupRelative = QStringLiteral("backups/") + targetHash(targetKey);
            QDir(pluginRoot.filePath(backupRelative)).removeRecursively();
        }
    }
    error.clear();
    return true;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool applyPlanToTarget(QVariantMap& plugin, const QVariantMap& mod, const QString& gamePath,
                       const QString& targetKey, const QVector<MappingPlan>& plan, QString& error) {
    const QString rootRelative = PluginService::targetRoot(mod);
    if (rootRelative.isEmpty()) {
        error = QStringLiteral("This mod has no target folder for plugin files.");
        return false;
    }
    const QDir gameRoot(gamePath);
    const QString rootAbsolute = rootRelative == QStringLiteral(".")
                                     ? gameRoot.absolutePath()
                                     : gameRoot.filePath(rootRelative);
    const QDir targetRoot(rootAbsolute);
    if (!QFileInfo(rootAbsolute).isDir() || QFileInfo(rootAbsolute).isSymLink()) {
        error = QStringLiteral("The target mod folder is missing or is a symbolic link.");
        return false;
    }
    const QDir payloadRoot(plugin.value("payloadPath").toString());
    const QString pluginRootPath = plugin.value("pluginRoot").toString();
    const QDir pluginRoot(pluginRootPath);
    const QVariantMap applied = plugin.value("pluginApplied").toMap();

    for (const MappingPlan& entry : plan) {
        if (containsSymlink(targetRoot, entry.destination)) {
            error =
                QStringLiteral("A target path contains a symbolic link: %1").arg(entry.destination);
            return false;
        }
    }

    QString revertError;
    if (applied.contains(targetKey)) {
        if (!revertInternal(plugin, rootAbsolute, targetKey, applied.value(targetKey).toMap(),
                            revertError)) {
            error = QStringLiteral("Could not re-apply: %1").arg(revertError);
            return false;
        }
        QVariantMap updatedApplied = plugin.value("pluginApplied").toMap();
        updatedApplied.remove(targetKey);
        plugin.insert("pluginApplied", updatedApplied);
        // A re-apply mutates the target even if the new mapping set later fails.
        // Callers receive changed=true through the outer result when they persist.
    }

    const QString backupFolderRelative = QStringLiteral("backups/") + targetHash(targetKey) +
                                         QLatin1Char('/') +
                                         QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString backupFolderAbsolute = pluginRoot.filePath(backupFolderRelative);
    QVariantList entries;
    const auto rollback = [&]() {
        for (auto it = entries.crbegin(); it != entries.crend(); ++it) {
            const QVariantMap entry = it->toMap();
            const QString destinationPath =
                targetRoot.filePath(entry.value("destination").toString());
            if (entry.value("action").toString() == QStringLiteral("replaced")) {
                const QString backupPath = pluginRoot.filePath(entry.value("backup").toString());
                QFile::remove(destinationPath);
                QFile::copy(backupPath, destinationPath);
            } else {
                QFile::remove(destinationPath);
            }
        }
        QDir(backupFolderAbsolute).removeRecursively();
    };

    for (const MappingPlan& entry : plan) {
        const QString sourcePath = payloadRoot.filePath(entry.source);
        const QString destinationPath = targetRoot.filePath(entry.destination);
        const QFileInfo destinationInfo(destinationPath);
        QString backupRelative;
        QString action = QStringLiteral("added");
        if (destinationInfo.exists()) {
            if (!isSafeRelativePath(entry.destination)) {
                rollback();
                error = QStringLiteral("A mapping destination is unsafe.");
                return false;
            }
            backupRelative = backupFolderRelative + QLatin1Char('/') + entry.destination;
            const QString backupAbsolute = pluginRoot.filePath(backupRelative);
            if (!QDir().mkpath(QFileInfo(backupAbsolute).absolutePath()) ||
                !QFile::copy(destinationPath, backupAbsolute)) {
                rollback();
                error = QStringLiteral("Could not back up %1 before replacing it.")
                            .arg(entry.destination);
                return false;
            }
            action = QStringLiteral("replaced");
            if (!QFile::remove(destinationPath)) {
                rollback();
                error = QStringLiteral("Could not replace %1.").arg(entry.destination);
                return false;
            }
        }
        if (!QDir().mkpath(QFileInfo(destinationPath).absolutePath()) ||
            !QFile::copy(sourcePath, destinationPath)) {
            if (action == QStringLiteral("replaced")) {
                const QString backupPath = pluginRoot.filePath(backupRelative);
                if (QFileInfo::exists(backupPath))
                    QFile::copy(backupPath, destinationPath);
            }
            rollback();
            error =
                QStringLiteral("Could not write %1 into the target mod.").arg(entry.destination);
            return false;
        }
        entries.append(QVariantMap{
            {"destination", entry.destination}, {"action", action}, {"backup", backupRelative}});
    }

    QVariantMap appliedMap = plugin.value("pluginApplied").toMap();
    appliedMap.insert(targetKey, QVariantMap{{"status", QStringLiteral("applied")},
                                             {"root", rootRelative},
                                             {"entries", entries}});
    plugin.insert("pluginApplied", appliedMap);
    error.clear();
    return true;
}
} // namespace

bool PluginService::isPlugin(const QVariantMap& mod) {
    return mod.value("type").toString() == QStringLiteral("Plugin");
}

QString PluginService::targetRoot(const QVariantMap& mod) {
    if (isPlugin(mod))
        return {};
    QVariantList components = mod.value("components").toList();
    if (components.isEmpty())
        components.append(mod);
    QString lmlRoot;
    QString rootFolder;
    QString directRoot;
    bool hasAsi = false;
    for (const QVariant& value : components) {
        const QVariantMap component = value.toMap();
        const QString type = component.value("type").toString();
        const QString path = QDir::fromNativeSeparators(component.value("path").toString());
        if (type == QStringLiteral("LML")) {
            if (lmlRoot.isEmpty() && isSafeRelativePath(path))
                lmlRoot = path;
        } else if (type == QStringLiteral("ROOT")) {
            if (rootFolder.isEmpty() && isSafeRelativePath(path))
                rootFolder = path;
        } else if (type == QStringLiteral("REPLACE")) {
            if (directRoot.isEmpty())
                directRoot = QStringLiteral("lml/replace");
        } else if (type == QStringLiteral("STREAM")) {
            if (directRoot.isEmpty())
                directRoot = QStringLiteral("lml/stream");
        } else if (type == QStringLiteral("ASI")) {
            hasAsi = true;
        }
    }
    if (!lmlRoot.isEmpty())
        return lmlRoot;
    if (!rootFolder.isEmpty())
        return rootFolder;
    if (!directRoot.isEmpty())
        return directRoot;
    if (hasAsi)
        return QStringLiteral(".");
    return {};
}

QStringList PluginService::targetFiles(const QString& gamePath, const QVariantMap& mod) {
    const QString rootRelative = targetRoot(mod);
    if (rootRelative.isEmpty() || gamePath.isEmpty())
        return {};
    const QDir gameRoot(gamePath);
    const QString rootAbsolute = rootRelative == QStringLiteral(".")
                                     ? gameRoot.absolutePath()
                                     : gameRoot.filePath(rootRelative);
    const QFileInfo rootInfo(rootAbsolute);
    if (!rootInfo.isDir() || rootInfo.isSymLink())
        return {};
    if (rootRelative == QStringLiteral(".")) {
        QStringList result;
        QVariantList components = mod.value("components").toList();
        if (components.isEmpty())
            components.append(mod);
        for (const QVariant& value : components) {
            const QVariantMap component = value.toMap();
            const QString path = QDir::fromNativeSeparators(component.value("path").toString());
            if (isSafeRelativePath(path))
                result.append(path);
        }
        result.removeDuplicates();
        result.sort(Qt::CaseInsensitive);
        return result;
    }
    QStringList result;
    QDirIterator iterator(rootAbsolute, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        const QString path = iterator.next();
        if (QFileInfo(path).isSymLink())
            continue;
        result.append(QDir::fromNativeSeparators(QDir(rootAbsolute).relativeFilePath(path)));
        if (result.size() >= 2000)
            break;
    }
    result.sort(Qt::CaseInsensitive);
    return result;
}

bool PluginService::appliedToTarget(const QVariantMap& plugin, const QString& targetKey) {
    return plugin.value("pluginApplied").toMap().contains(targetKey);
}

QStringList PluginService::appliedTargetKeys(const QVariantMap& plugin) {
    return plugin.value("pluginApplied").toMap().keys();
}

bool PluginService::setTargets(QVariantMap& plugin, const QStringList& targetKeys,
                               const QVariantList& mods) {
    if (!isPlugin(plugin))
        return false;
    QStringList unique;
    for (const QString& key : targetKeys) {
        if (unique.contains(key))
            continue;
        const QVariantMap mod = findMod(mods, key);
        if (mod.isEmpty() || isPlugin(mod) || targetRoot(mod).isEmpty())
            return false;
        unique.append(key);
    }
    const QStringList previous = plugin.value("pluginTargets").toStringList();
    QStringList sortedUnique = unique;
    sortedUnique.sort(Qt::CaseInsensitive);
    QStringList sortedPrevious = previous;
    sortedPrevious.sort(Qt::CaseInsensitive);
    if (sortedUnique == sortedPrevious)
        return true;
    plugin.insert("pluginTargets", unique);
    markOutdated(plugin);
    return true;
}

bool PluginService::addMapping(QVariantMap& plugin, const QString& source,
                               const QString& destination) {
    if (!isPlugin(plugin))
        return false;
    QString sourcePath = QDir::fromNativeSeparators(source.trimmed());
    const bool folder = sourcePath.endsWith(QLatin1Char('/'));
    if (folder)
        sourcePath.chop(1);
    if (!isSafeRelativePath(sourcePath))
        return false;
    const QString destinationText = destination.trimmed();
    const QString normalizedDestination =
        destinationText.isEmpty() || destinationText == QStringLiteral(".")
            ? QStringLiteral(".")
            : QDir::cleanPath(QDir::fromNativeSeparators(destinationText));
    if (!isSafeDestination(normalizedDestination, folder))
        return false;
    if (!folder && (normalizedDestination == QStringLiteral(".") ||
                    normalizedDestination.endsWith(QLatin1Char('/'))))
        return false;

    const QStringList members = plugin.value("members").toStringList();
    const QString prefix = sourcePath + QLatin1Char('/');
    const bool exists =
        folder ? std::any_of(members.cbegin(), members.cend(),
                             [&prefix](const QString& member) { return member.startsWith(prefix); })
               : members.contains(sourcePath);
    if (!exists)
        return false;
    QVariantList mappings = plugin.value("pluginMappings").toList();
    const QString kind = folder ? QStringLiteral("folder") : QStringLiteral("file");
    for (const QVariant& value : mappings) {
        const QVariantMap mapping = value.toMap();
        if (mapping.value("source").toString() == sourcePath &&
            mapping.value("kind").toString() == kind &&
            mapping.value("destination").toString() == normalizedDestination)
            return true;
    }
    mappings.append(QVariantMap{
        {"source", sourcePath}, {"kind", kind}, {"destination", normalizedDestination}});
    plugin.insert("pluginMappings", mappings);
    markOutdated(plugin);
    return true;
}

bool PluginService::updateMapping(QVariantMap& plugin, int index, const QString& destination) {
    if (!isPlugin(plugin))
        return false;
    QVariantList mappings = plugin.value("pluginMappings").toList();
    if (index < 0 || index >= mappings.size())
        return false;
    QVariantMap mapping = mappings.at(index).toMap();
    const bool folder = mapping.value("kind").toString() == QStringLiteral("folder");
    const QString destinationText = destination.trimmed();
    const QString normalizedDestination =
        destinationText.isEmpty() || destinationText == QStringLiteral(".")
            ? QStringLiteral(".")
            : QDir::cleanPath(QDir::fromNativeSeparators(destinationText));
    if (!isSafeDestination(normalizedDestination, folder))
        return false;
    if (!folder && (normalizedDestination == QStringLiteral(".") ||
                    normalizedDestination.endsWith(QLatin1Char('/'))))
        return false;
    if (mapping.value("destination").toString() == normalizedDestination)
        return true;
    mapping.insert("destination", normalizedDestination);
    mappings[index] = mapping;
    plugin.insert("pluginMappings", mappings);
    markOutdated(plugin);
    return true;
}

bool PluginService::removeMapping(QVariantMap& plugin, int index) {
    if (!isPlugin(plugin))
        return false;
    QVariantList mappings = plugin.value("pluginMappings").toList();
    if (index < 0 || index >= mappings.size())
        return false;
    mappings.removeAt(index);
    plugin.insert("pluginMappings", mappings);
    markOutdated(plugin);
    return true;
}

PluginService::ApplyResult PluginService::apply(QVariantMap& plugin, const QVariantList& mods,
                                                const QString& gamePath) {
    ApplyResult result;
    if (!isPlugin(plugin)) {
        result.error = QStringLiteral("This mod is not a Plugin.");
        return result;
    }
    const QStringList targets = plugin.value("pluginTargets").toStringList();
    if (targets.isEmpty()) {
        result.error = QStringLiteral("Select at least one target mod before applying.");
        return result;
    }
    if (plugin.value("pluginMappings").toList().isEmpty()) {
        result.error = QStringLiteral("Add at least one mapping before applying.");
        return result;
    }
    for (const QString& targetKey : targets) {
        const QVariantMap target = findMod(mods, targetKey);
        if (target.isEmpty() || isPlugin(target) || targetRoot(target).isEmpty()) {
            result.error = QStringLiteral(
                "A selected target mod is no longer available. Update the target list.");
            return result;
        }
        QVector<MappingPlan> plan;
        QString planError;
        if (!buildPlan(plugin, targetRoot(target), plan, planError)) {
            result.error = std::move(planError);
            return result;
        }
        // Validate every target before writing any of them so a bad target does not
        // leave a half-applied set.
        const QString rootRelative = targetRoot(target);
        const QString rootAbsolute = rootRelative == QStringLiteral(".")
                                         ? QDir(gamePath).absolutePath()
                                         : QDir(gamePath).filePath(rootRelative);
        if (!QFileInfo(rootAbsolute).isDir() || QFileInfo(rootAbsolute).isSymLink()) {
            result.error = QStringLiteral("The target mod folder for %1 is missing or unsafe.")
                               .arg(target.value("name").toString());
            return result;
        }
        for (const MappingPlan& entry : plan) {
            if (containsSymlink(QDir(rootAbsolute), entry.destination)) {
                result.error = QStringLiteral("A target path contains a symbolic link: %1")
                                   .arg(entry.destination);
                return result;
            }
        }
    }

    for (const QString& targetKey : targets) {
        const QVariantMap target = findMod(mods, targetKey);
        QVector<MappingPlan> plan;
        QString planError;
        if (PluginService::appliedToTarget(plugin, targetKey))
            result.changed = true;
        if (!buildPlan(plugin, targetRoot(target), plan, planError) ||
            !applyPlanToTarget(plugin, target, gamePath, targetKey, plan, planError)) {
            result.error = std::move(planError);
            return result;
        }
        result.changed = true;
    }
    result.success = true;
    plugin.insert("pluginApplied", plugin.value("pluginApplied").toMap());
    return result;
}

PluginService::ApplyResult
PluginService::revertTarget(QVariantMap& plugin, const QVariantList& mods,
                            const QString& gamePath, // NOLINT(bugprone-easily-swappable-parameters)
                            const QString& targetKey) {
    ApplyResult result;
    if (!isPlugin(plugin)) {
        result.error = QStringLiteral("This mod is not a Plugin.");
        return result;
    }
    QVariantMap applied = plugin.value("pluginApplied").toMap();
    if (!applied.contains(targetKey)) {
        result.error = QStringLiteral("This plugin has no applied changes for that mod.");
        return result;
    }
    const QVariantMap record = applied.value(targetKey).toMap();
    const QVariantMap target = findMod(mods, targetKey);
    QString rootRelative = record.value("root").toString();
    if (!target.isEmpty())
        rootRelative = targetRoot(target);
    if (rootRelative.isEmpty()) {
        result.error = QStringLiteral("The target mod can no longer be located. Restore its "
                                      "folder before reverting this plugin.");
        return result;
    }
    const QString rootAbsolute = rootRelative == QStringLiteral(".")
                                     ? QDir(gamePath).absolutePath()
                                     : QDir(gamePath).filePath(rootRelative);
    if (!QFileInfo(rootAbsolute).isDir() || QFileInfo(rootAbsolute).isSymLink()) {
        result.error = QStringLiteral("The target mod folder is missing or is a symbolic link.");
        return result;
    }
    QString revertError;
    if (!revertInternal(plugin, rootAbsolute, targetKey, record, revertError)) {
        result.error = std::move(revertError);
        return result;
    }
    applied.remove(targetKey);
    plugin.insert("pluginApplied", applied);
    result.success = true;
    result.changed = true;
    return result;
}

bool PluginService::mergeUpdatedPlugin(const QVariantMap& existing, QVariantMap& incoming,
                                       QString& error) {
    error.clear();
    if (!isPlugin(existing) || !isPlugin(incoming)) {
        error = QStringLiteral("Only plugins can merge update state.");
        return false;
    }
    const QString oldRoot = existing.value("pluginRoot").toString();
    const QString newRoot = incoming.value("pluginRoot").toString();
    if (oldRoot.isEmpty() || newRoot.isEmpty()) {
        error = QStringLiteral("The plugin library folder is missing.");
        return false;
    }
    if (QDir(oldRoot).exists()) {
        if (!copyDirectory(QDir(oldRoot).filePath(QStringLiteral("backups")),
                           QDir(newRoot).filePath(QStringLiteral("backups")))) {
            error = QStringLiteral("Could not preserve plugin backups while updating the plugin.");
            return false;
        }
    }
    incoming.insert("pluginMappings", existing.value("pluginMappings").toList());
    incoming.insert("pluginTargets", existing.value("pluginTargets").toStringList());
    QVariantMap applied = existing.value("pluginApplied").toMap();
    for (auto it = applied.begin(); it != applied.end(); ++it) {
        QVariantMap record = it.value().toMap();
        record.insert("status", QStringLiteral("outdated"));
        it.value() = record;
    }
    incoming.insert("pluginApplied", applied);
    if (!oldRoot.isEmpty() && oldRoot != newRoot)
        QDir(oldRoot).removeRecursively();
    return true;
}
