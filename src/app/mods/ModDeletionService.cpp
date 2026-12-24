#include "ModDeletionService.h"

#include "ModComponents.h"

#include <QDir>
#include <QDirIterator>
#include <QDomDocument>
#include <QDomElement>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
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
} // namespace

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
ModDeletionService::Result ModDeletionService::remove(const QString& gamePath, const QString& type,
                                                      const QString& targetPath,
                                                      const QStringList& selectedFiles,
                                                      const QVariantMap& mod,
                                                      const QString& modKey) {
    ModDeletionService::Result result;
    result.modKey = modKey;
    result.targetPath = targetPath;
    if (type == QStringLiteral("Plugin")) {
        const QString pluginRoot = mod.value("pluginRoot").toString();
        const QFileInfo rootInfo(pluginRoot);
        if (pluginRoot.isEmpty() || !rootInfo.isDir() || rootInfo.isSymLink()) {
            result.error = QStringLiteral("The plugin library folder is missing or unsafe.");
            return result;
        }
        if (!QDir(pluginRoot).removeRecursively()) {
            result.error = QStringLiteral("Could not remove the plugin source files.");
            return result;
        }
        result.targetRemoved = true;
        result.changed = true;
        result.success = true;
        return result;
    }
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
        QStringList lmlFolders;
        QStringList rootFolders;
        int asiCount = 0;
        int lmlCount = 0;
        int rootCount = 0;
        int directCount = 0;
        for (const QVariant& item : components) {
            const QVariantMap component = item.toMap();
            const QString componentType = component.value("type").toString();
            const QString path = QDir::fromNativeSeparators(component.value("path").toString());
            if ((componentType != "ASI" && componentType != "LML" && componentType != "ROOT" &&
                 !ModComponents::isDirectLmlType(componentType)) ||
                !isSafeRelativePath(path) || targetPaths.contains(path)) {
                result.error = QStringLiteral("A mixed mod component has an invalid target path.");
                return result;
            }
            if (componentType == "ASI" &&
                (path.contains('/') || !(path.endsWith(".asi", Qt::CaseInsensitive) ||
                                         path.endsWith(".asi.disabled", Qt::CaseInsensitive)))) {
                result.error = QStringLiteral("The ASI component is not a root-level plugin.");
                return result;
            }
            if (componentType == "ASI")
                ++asiCount;
            if (ModComponents::isDirectLmlType(componentType)) {
                if (!ModComponents::isDirectLmlPath(path) || QFileInfo(path).fileName().isEmpty()) {
                    result.error =
                        QStringLiteral("The direct LML component is not a replace or stream file.");
                    return result;
                }
                ++directCount;
            }
            if (componentType == "LML") {
                const QStringList parts = path.split('/');
                if (parts.size() != 2 ||
                    parts.constFirst().compare("lml", Qt::CaseInsensitive) != 0) {
                    result.error =
                        QStringLiteral("The LML component is not an immediate mod folder.");
                    return result;
                }
                const QString& folder = parts.constLast();
                if (lmlFolders.contains(folder, Qt::CaseInsensitive)) {
                    result.error =
                        QStringLiteral("A mod bundle contains the same LML folder twice.");
                    return result;
                }
                lmlFolders.append(folder);
                ++lmlCount;
            }
            if (componentType == "ROOT") {
                if (path.contains('/') ||
                    path.compare(QStringLiteral("lml"), Qt::CaseInsensitive) == 0) {
                    result.error =
                        QStringLiteral("The ROOT component is not an immediate game-root folder.");
                    return result;
                }
                if (rootFolders.contains(path, Qt::CaseInsensitive)) {
                    result.error =
                        QStringLiteral("A mod bundle contains the same root folder twice.");
                    return result;
                }
                rootFolders.append(path);
                ++rootCount;
            }
            if (containsSymlink(root, path)) {
                result.error = QStringLiteral("A mod component contains a symbolic link.");
                return result;
            }
            const QFileInfo info(root.filePath(path));
            if (!info.exists() || info.isSymLink() ||
                ((componentType == "ASI" || ModComponents::isDirectLmlType(componentType)) &&
                 !info.isFile()) ||
                ((componentType == "LML" || componentType == "ROOT") && !info.isDir())) {
                result.error =
                    QStringLiteral("A mod component is missing or has the wrong file type.");
                return result;
            }
            if ((componentType == "LML" || componentType == "ROOT") &&
                containsSymlinkInTree(info.absoluteFilePath())) {
                result.error =
                    QStringLiteral("The LML component contains a link or unsupported file.");
                return result;
            }
            targetPaths.append(path);
        }
        if (asiCount + lmlCount + rootCount + directCount < 2) {
            result.error = QStringLiteral("A mod bundle must include at least two components.");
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

        QDomDocument updatedDocument;
        QByteArray originalXml;
        bool updateRegistration = false;
        const QString xmlPath = root.filePath("lml/mods.xml");
        QFile xmlFile(xmlPath);
        if (!lmlFolders.isEmpty() && QFileInfo::exists(xmlPath)) {
            if (QFileInfo(xmlPath).isSymLink() || !xmlFile.open(QIODevice::ReadOnly)) {
                result.error = QStringLiteral("Could not read lml/mods.xml for the LML component.");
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
            for (const QString& folder : lmlFolders) {
                QDomElement registration;
                int matches = 0;
                const QDomNodeList nodes = updatedDocument.elementsByTagName("Mod");
                for (int index = 0; index < nodes.size(); ++index) {
                    const QDomElement entry = nodes.at(index).toElement();
                    if (lmlFolderKey(entry.attribute("folder")) != folder.toCaseFolded())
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

        const auto renameSibling = [](QDir parent, const QString& fromName, const QString& toName,
                                      bool directory) {
            return directory ? parent.rename(fromName, toName)
                             : QFile::rename(parent.filePath(fromName), parent.filePath(toName));
        };
        const auto restoreStaged = [&root, &renameSibling](const StagedTarget& staged) {
            const QFileInfo stagedInfo(root.filePath(staged.stagedPath));
            const QFileInfo originalInfo(root.filePath(staged.originalPath));
            return renameSibling(stagedInfo.dir(), stagedInfo.fileName(), originalInfo.fileName(),
                                 stagedInfo.isDir());
        };
        QList<StagedTarget> stagedTargets;
        for (const QVariant& item : components) {
            const QVariantMap component = item.toMap();
            const QString componentType = component.value("type").toString();
            const QString path = QDir::fromNativeSeparators(component.value("path").toString());
            const QFileInfo info(root.filePath(path));
            const QString stageName = QStringLiteral(".satchel-delete-") +
                                      QUuid::createUuid().toString(QUuid::WithoutBraces);
            const QDir parent = info.dir();
            const QString stagePath = parent.filePath(stageName);
            const bool staged = renameSibling(parent, info.fileName(), stageName, info.isDir());
            if (!staged) {
                for (auto it = stagedTargets.crbegin(); it != stagedTargets.crend(); ++it)
                    restoreStaged(*it);
                result.error = QStringLiteral("Could not stage a mod component for deletion.");
                return result;
            }
            stagedTargets.append({componentType, path,
                                  QDir::fromNativeSeparators(root.relativeFilePath(stagePath))});
        }

        if (updateRegistration) {
            QSaveFile output(xmlPath);
            const QByteArray updatedXml = updatedDocument.toByteArray(2);
            if (!output.open(QIODevice::WriteOnly) ||
                output.write(updatedXml) != updatedXml.size() || !output.commit()) {
                bool restored = true;
                for (auto it = stagedTargets.crbegin(); it != stagedTargets.crend(); ++it)
                    restored &= restoreStaged(*it);
                result.error =
                    restored
                        ? QStringLiteral("Could not update lml/mods.xml. All bundle components "
                                         "were restored.")
                        : QStringLiteral(
                              "Could not update lml/mods.xml or restore all bundle components.");
                result.changed = !restored || !result.removedFiles.isEmpty();
                result.targetRemoved = !restored;
                return result;
            }
        }

        for (const StagedTarget& staged : std::as_const(stagedTargets)) {
            const QString stagedAbsolute = root.filePath(staged.stagedPath);
            const bool removed = (staged.type == "LML" || staged.type == "ROOT")
                                     ? QDir(stagedAbsolute).removeRecursively()
                                     : QFile::remove(stagedAbsolute);
            if (!removed) {
                result.error =
                    QStringLiteral("Deletion was partial. A staged component remains at %1.")
                        .arg(staged.stagedPath);
                result.changed = true;
                result.targetRemoved = true;
                break;
            }
            if (staged.type == "LML" || staged.type == "ROOT")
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
            result.error = QStringLiteral("The LML folder contains a link or unsupported file.");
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
                result.error =
                    QStringLiteral("Could not read lml/mods.xml: %1").arg(xmlFile.errorString());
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
    } else if (ModComponents::isDirectLmlType(type)) {
        if (!ModComponents::isDirectLmlPath(targetPath) ||
            QFileInfo(targetPath).fileName().isEmpty()) {
            result.error = QStringLiteral("The direct LML target is not a replace or stream file.");
            return result;
        }
        const QFileInfo targetInfo(targetAbsolute);
        if (!targetInfo.exists() || !targetInfo.isFile() || targetInfo.isSymLink()) {
            result.error =
                QStringLiteral("The direct LML file is missing or is not a regular file.");
            return result;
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
    } else if (ModComponents::isDirectLmlType(type)) {
        if (!QFile::remove(targetAbsolute)) {
            result.error = QStringLiteral("Could not remove the direct LML file. Some "
                                          "associated files may already have been deleted.");
            return result;
        }
        result.removedFiles.append(targetPath);
        result.targetRemoved = true;
    } else if (updateRegistration) {
        QDir lmlDirectory(root.filePath(QStringLiteral("lml")));
        const QString stagedFolder =
            QStringLiteral(".satchel-delete-") + QUuid::createUuid().toString(QUuid::WithoutBraces);
        if (!lmlDirectory.rename(folderName, stagedFolder)) {
            result.error = QStringLiteral("Could not stage the LML folder for deletion.");
            return result;
        }
        QSaveFile output(xmlPath);
        const QByteArray updatedXml = updatedDocument.toByteArray(2);
        if (!output.open(QIODevice::WriteOnly) || output.write(updatedXml) != updatedXml.size() ||
            !output.commit()) {
            const bool folderRestored = lmlDirectory.rename(stagedFolder, folderName);
            if (!folderRestored) {
                result.targetRemoved = true;
                result.removedFolders.append(targetPath);
                result.changed = true;
            }
            result.error =
                folderRestored
                    ? QStringLiteral("Could not update lml/mods.xml. The LML folder was restored.")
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
}
