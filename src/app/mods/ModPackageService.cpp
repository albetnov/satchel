#include "ModPackageService.h"

#include "ModComponents.h"

#include "../dependencies/ArchiveExtractor.h"
#include "../dependencies/FileTransaction.h"

#include <QByteArray>
#include <QDir>
#include <QDirIterator>
#include <QDomDocument>
#include <QDomElement>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QTemporaryDir>
#include <QUrl>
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

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool isSafeStagedFile(const QString& rootPath, const QString& relativePath) {
    if (!isSafeRelativePath(relativePath))
        return false;
    const QDir root(rootPath);
    const QStringList components =
        QDir::fromNativeSeparators(relativePath).split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QString current = root.absolutePath();
    for (qsizetype index = 0; index < components.size(); ++index) {
        current = QDir(current).filePath(components.at(index));
        const QFileInfo info(current);
        if (info.isSymLink())
            return false;
        if (index + 1 < components.size() && !info.isDir())
            return false;
    }
    const QFileInfo target(current);
    const QString canonicalRoot =
        QDir::fromNativeSeparators(QFileInfo(root.absolutePath()).canonicalFilePath());
    return target.isFile() && !canonicalRoot.isEmpty() &&
           QDir::fromNativeSeparators(target.canonicalFilePath()).startsWith(canonicalRoot + '/');
}

QString lmlFolderKey(const QString& folder) {
    QString normalized = QDir::fromNativeSeparators(folder.trimmed());
    while (normalized.startsWith(QStringLiteral("./")))
        normalized.remove(0, 2);
    return QFileInfo(normalized).fileName().toCaseFolded();
}

bool isDefaultIgnoredPackageFile(const QString& file) {
    const QString normalized = QDir::fromNativeSeparators(file);
    const QString suffix = QFileInfo(normalized).suffix().toCaseFolded();
    if (suffix == QStringLiteral("md") || suffix == QStringLiteral("pdf"))
        return true;
    // Root-level placeholders and text notes are ignored by default, but
    // extensionless files and .txt files in subfolders may be mod config.
    return !normalized.contains('/') && (suffix.isEmpty() || suffix == QStringLiteral("txt"));
}

QStringList defaultIncludedFiles(const QStringList& files) {
    // Everything except documentation starts included, so preserve-layout
    // packages (e.g. an extra folder copied to the game root) install
    // completely; users can exclude individual files in the review tree.
    QStringList included;
    for (const QString& file : files) {
        if (!isDefaultIgnoredPackageFile(file))
            included.append(file);
    }
    return included;
}

bool packageHasLmlRootInternal(const QStringList& files) {
    return std::any_of(files.cbegin(), files.cend(), [](const QString& file) {
        return QDir::fromNativeSeparators(file).startsWith(QStringLiteral("lml/"),
                                                           Qt::CaseInsensitive);
    });
}

bool packageHasRootAsiInternal(const QStringList& files) {
    return std::any_of(files.cbegin(), files.cend(), [](const QString& file) {
        const QString normalized = QDir::fromNativeSeparators(file);
        return !normalized.contains('/') &&
               normalized.endsWith(QStringLiteral(".asi"), Qt::CaseInsensitive);
    });
}

QString packageLmlFolderInternal(const QStringList& files);

int packageLmlFolderCountInternal(const QStringList& files) {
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
    return static_cast<int>(folders.size());
}

bool packageHasMixedLayoutInternal(const QStringList& files) {
    return packageHasRootAsiInternal(files) && packageHasLmlRootInternal(files) &&
           packageLmlFolderCountInternal(files) > 0;
}

QStringList packageLmlFoldersInternal(const QStringList& files) {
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

bool packageHasNonLmlContentInternal(const QStringList& files) {
    return std::any_of(files.cbegin(), files.cend(), [](const QString& file) {
        const QString normalized = QDir::fromNativeSeparators(file);
        if (normalized.startsWith(QStringLiteral("lml/"), Qt::CaseInsensitive))
            return false;
        return !isDefaultIgnoredPackageFile(normalized);
    });
}

QString suggestedPackageTargetInternal(const QStringList& files, bool topAsi, bool lmlEvidence) {
    if (packageHasMixedLayoutInternal(files))
        return QStringLiteral("MIXED");
    const bool hasTopInstallXml =
        std::any_of(files.cbegin(), files.cend(), [](const QString& file) {
            return QDir::fromNativeSeparators(file).compare(QStringLiteral("install.xml"),
                                                            Qt::CaseInsensitive) == 0;
        });
    // Preserve-layout packages authored for the game root (an lml/<folder>
    // plus sibling content such as an NA/ folder, or a root ASI next to a
    // loose install.xml) map to the mixed target, which copies paths as-is.
    if ((packageLmlFolderCountInternal(files) > 0 && packageHasNonLmlContentInternal(files)) ||
        (topAsi && hasTopInstallXml))
        return QStringLiteral("MIXED");
    if (topAsi != lmlEvidence)
        return topAsi ? QStringLiteral("ASI") : QStringLiteral("LML");
    return {};
}

QString packageLmlFolderInternal(const QStringList& files) {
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

QString firstPackageFolderInternal(const QStringList& files) {
    for (const QString& file : files) {
        const QString normalized = QDir::fromNativeSeparators(file);
        const qsizetype separator = normalized.indexOf('/');
        if (separator > 0)
            return normalized.left(separator);
    }
    return {};
}

QStringList packageFoldersInternal(const QStringList& files) {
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

QString lmlFolderNameInPathInternal(const QString& path) {
    const QStringList components = QDir::fromNativeSeparators(path).split('/', Qt::SkipEmptyParts);
    for (qsizetype index = 0; index + 1 < components.size(); ++index) {
        if (components.at(index).compare(QStringLiteral("lml"), Qt::CaseInsensitive) == 0)
            return components.at(index + 1);
    }
    return {};
}

QString suggestedPackageNameInternal(const QStringList& files) {
    for (const QString& file : files) {
        const QString normalized = QDir::fromNativeSeparators(file);
        if (!normalized.contains(QLatin1Char('/')) &&
            normalized.endsWith(QStringLiteral(".asi"), Qt::CaseInsensitive))
            return QFileInfo(normalized).completeBaseName();
    }
    for (const QString& file : files) {
        const QString normalized = QDir::fromNativeSeparators(file);
        const QStringList parts = normalized.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        if (parts.size() == 3 &&
            parts.constFirst().compare(QStringLiteral("lml"), Qt::CaseInsensitive) == 0 &&
            parts.constLast().compare(QStringLiteral("install.xml"), Qt::CaseInsensitive) == 0)
            return parts.at(1);
    }
    return packageLmlFolderInternal(files);
}

QString singleTopFolderInternal(const QStringList& files) {
    if (files.isEmpty())
        return {};
    const QString first = QDir::fromNativeSeparators(files.constFirst())
                              .split(QLatin1Char('/'), Qt::SkipEmptyParts)
                              .constFirst();
    const bool allUnderFirst = std::all_of(files.cbegin(), files.cend(), [&](const QString& file) {
        const QStringList parts =
            QDir::fromNativeSeparators(file).split(QLatin1Char('/'), Qt::SkipEmptyParts);
        return parts.size() > 1 && parts.constFirst().compare(first, Qt::CaseInsensitive) == 0;
    });
    return allUnderFirst ? first : QString{};
}

// File path and target are distinct values supplied by the package preview.
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QString packagePathForTargetInternal(const QString& file, const QString& target, bool hasLmlRoot,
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

QString stripFomodBase(const QString& file, const QString& basePath);

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QStringList packageDestinationsForTargetInternal(const QString& file, const QString& target,
                                                 const QString& modName, bool hasLmlRoot,
                                                 const QString& lmlFolder,
                                                 const QStringList& lmlFolders,
                                                 const QHash<QString, QString>& fomodDestinations,
                                                 const QString& fomodBasePath) {
    const QString relative = QDir::fromNativeSeparators(file);
    const QString firstLmlFolder = lmlFolders.isEmpty() ? QString{} : lmlFolders.constFirst();
    const bool multipleLmlFolders = lmlFolders.size() > 1;

    if (target == QStringLiteral("FOMOD")) {
        const QString resolved = fomodDestinations.value(relative);
        if (!resolved.isEmpty())
            return {resolved};
        return {stripFomodBase(relative, fomodBasePath)};
    }

    if (target == QStringLiteral("MIXED")) {
        // Preserve authored paths in the game folder as-is (lml/<folder>
        // content and sibling game-root folders alike); only a loose root
        // install.xml needs a folder to live under.
        if (relative.compare(QStringLiteral("install.xml"), Qt::CaseInsensitive) == 0) {
            const QString folder = multipleLmlFolders ? firstLmlFolder
                                   : firstLmlFolder.isEmpty()
                                       ? (lmlFolder.isEmpty() ? modName : lmlFolder)
                                       : firstLmlFolder;
            return {QStringLiteral("lml/") + folder + QStringLiteral("/install.xml")};
        }
        return {relative};
    }

    if (target == QStringLiteral("LML")) {
        if (multipleLmlFolders) {
            if (relative.startsWith(QStringLiteral("lml/"), Qt::CaseInsensitive)) {
                QString destination = relative;
                destination.replace(0, 4, QStringLiteral("lml/"));
                return {destination};
            }
            return {QStringLiteral("lml/") + firstLmlFolder + QLatin1Char('/') + relative};
        }
        const QString sourceFolder = firstLmlFolder.isEmpty() ? lmlFolder : firstLmlFolder;
        const QString packagePath =
            packagePathForTargetInternal(relative, target, hasLmlRoot, sourceFolder);
        return {QStringLiteral("lml/") + modName + QLatin1Char('/') + packagePath};
    }

    return {packagePathForTargetInternal(relative, target, hasLmlRoot, {})};
}

QStringList installedLmlFolders(const QVariantList& members) {
    QSet<QString> folderKeys;
    QHash<QString, QString> folders;
    for (const QVariant& member : members) {
        const QStringList parts = QDir::fromNativeSeparators(member.toString()).split('/');
        if (parts.size() < 3 || parts.constFirst().compare("lml", Qt::CaseInsensitive) != 0)
            continue;
        // lml/replace and lml/stream are LML's built-in folders, not mods:
        // they load without a mods.xml registration of their own.
        if (parts.at(1).compare(QStringLiteral("replace"), Qt::CaseInsensitive) == 0 ||
            parts.at(1).compare(QStringLiteral("stream"), Qt::CaseInsensitive) == 0)
            continue;
        folders.insert(parts.at(1).toCaseFolded(), parts.at(1));
        folderKeys.insert(parts.at(1).toCaseFolded());
    }
    QStringList result;
    for (const QString& key : std::as_const(folderKeys))
        result.append(folders.value(key));
    result.sort(Qt::CaseInsensitive);
    return result;
}

struct FomodEffectiveState {
    QHash<QString, QString> flags;
    QSet<qsizetype> visibleSteps;
    QSet<QString> visibleGroups;
};

FomodEffectiveState computeFomodState(const FomodInstaller::Module& module,
                                      const QSet<QString>& selections, const QString& gamePath) {
    FomodEffectiveState state;
    for (qsizetype stepIndex = 0; stepIndex < module.steps.size(); ++stepIndex) {
        const FomodInstaller::Step& step = module.steps.at(stepIndex);
        if (step.visible &&
            !FomodInstaller::evaluate(*step.visible, state.flags, gamePath, nullptr))
            continue;
        state.visibleSteps.insert(stepIndex);
        for (qsizetype groupIndex = 0; groupIndex < step.groups.size(); ++groupIndex) {
            const FomodInstaller::Group& group = step.groups.at(groupIndex);
            if (group.visible &&
                !FomodInstaller::evaluate(*group.visible, state.flags, gamePath, nullptr))
                continue;
            state.visibleGroups.insert(QStringLiteral("%1.%2").arg(stepIndex).arg(groupIndex));
            for (qsizetype pluginIndex = 0; pluginIndex < group.plugins.size(); ++pluginIndex) {
                const FomodInstaller::Plugin& plugin = group.plugins.at(pluginIndex);
                if (!FomodInstaller::isUsable(plugin) ||
                    !selections.contains(FomodInstaller::pluginKey(static_cast<int>(stepIndex),
                                                                   static_cast<int>(groupIndex),
                                                                   static_cast<int>(pluginIndex))))
                    continue;
                for (const auto& flag : plugin.conditionFlags)
                    state.flags.insert(flag.first, flag.second);
                if (!plugin.name.isEmpty())
                    state.flags.insert(plugin.name, QStringLiteral("selected"));
                const bool radioGroup =
                    group.type.compare(QStringLiteral("SelectExactlyOne"), Qt::CaseInsensitive) ==
                        0 ||
                    group.type.compare(QStringLiteral("SelectAtMostOne"), Qt::CaseInsensitive) == 0;
                if (radioGroup && !group.name.isEmpty())
                    state.flags.insert(group.name, plugin.name);
            }
        }
    }
    return state;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QString stripFomodBase(const QString& file, const QString& basePath) {
    if (basePath.isEmpty())
        return file;
    const QString prefix = basePath + QLatin1Char('/');
    return file.startsWith(prefix, Qt::CaseInsensitive) ? file.mid(prefix.size()) : file;
}

QHash<QString, QString> resolveFomodFiles(const FomodInstaller::Module& module,
                                          const QStringList& packageFiles, const QString& basePath,
                                          const QSet<QString>& selections,
                                          const FomodEffectiveState& state,
                                          const QString& gamePath) {
    QHash<QString, QString> filesByFolded;
    for (const QString& file : packageFiles)
        filesByFolded.insert(file.toCaseFolded(), file);

    QHash<QString, QString> destinations;
    const QString fomodPrefix =
        basePath.isEmpty() ? QStringLiteral("fomod/") : basePath + QStringLiteral("/fomod/");
    const auto addEntries = [&](QList<FomodInstaller::FileEntry> entries) {
        std::stable_sort(entries.begin(), entries.end(), [](const auto& left, const auto& right) {
            return left.priority < right.priority;
        });
        for (const FomodInstaller::FileEntry& entry : entries) {
            if (entry.source.isEmpty() || entry.source == QStringLiteral("."))
                continue;
            const QString stagedSource =
                basePath.isEmpty() ? entry.source : basePath + QLatin1Char('/') + entry.source;
            if (stagedSource.startsWith(fomodPrefix, Qt::CaseInsensitive) ||
                stagedSource.compare(fomodPrefix.chopped(1), Qt::CaseInsensitive) == 0)
                continue;
            if (entry.isFolder) {
                QString destinationBase = entry.hasDestination ? entry.destination : entry.source;
                if (destinationBase == QStringLiteral("."))
                    destinationBase.clear();
                const QString foldedPrefix = stagedSource.toCaseFolded() + QLatin1Char('/');
                for (const QString& file : packageFiles) {
                    if (!file.toCaseFolded().startsWith(foldedPrefix))
                        continue;
                    const QString inside = file.mid(foldedPrefix.size());
                    const QString destination = destinationBase.isEmpty()
                                                    ? inside
                                                    : destinationBase + QLatin1Char('/') + inside;
                    const QString clean = QDir::cleanPath(destination);
                    if (isSafeRelativePath(clean))
                        destinations.insert(file, clean);
                }
            } else {
                const QString actual = filesByFolded.value(stagedSource.toCaseFolded());
                if (actual.isEmpty())
                    continue;
                QString destination;
                if (entry.hasDestination && entry.destination != QStringLiteral(".") &&
                    !entry.destination.isEmpty()) {
                    destination = entry.destinationIsFolder ? entry.destination + QLatin1Char('/') +
                                                                  QFileInfo(entry.source).fileName()
                                                            : entry.destination;
                } else {
                    destination = entry.source;
                }
                const QString clean = QDir::cleanPath(destination);
                if (isSafeRelativePath(clean))
                    destinations.insert(actual, clean);
            }
        }
    };

    addEntries(module.requiredFiles);
    for (qsizetype stepIndex = 0; stepIndex < module.steps.size(); ++stepIndex) {
        if (!state.visibleSteps.contains(stepIndex))
            continue;
        const FomodInstaller::Step& step = module.steps.at(stepIndex);
        for (qsizetype groupIndex = 0; groupIndex < step.groups.size(); ++groupIndex) {
            if (!state.visibleGroups.contains(
                    QStringLiteral("%1.%2").arg(stepIndex).arg(groupIndex)))
                continue;
            const FomodInstaller::Group& group = step.groups.at(groupIndex);
            for (qsizetype pluginIndex = 0; pluginIndex < group.plugins.size(); ++pluginIndex) {
                if (selections.contains(FomodInstaller::pluginKey(static_cast<int>(stepIndex),
                                                                  static_cast<int>(groupIndex),
                                                                  static_cast<int>(pluginIndex))))
                    addEntries(group.plugins.at(pluginIndex).files);
            }
        }
    }
    for (const FomodInstaller::Pattern& pattern : module.patterns) {
        if (!pattern.dependencies ||
            FomodInstaller::evaluate(*pattern.dependencies, state.flags, gamePath, nullptr))
            addEntries(pattern.files);
    }
    return destinations;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QString fomodImageUrl(const QString& stageRoot, const QString& basePath, const QString& image) {
    if (image.isEmpty() || image == QStringLiteral("."))
        return {};
    const QStringList candidates{basePath.isEmpty() ? image : basePath + QLatin1Char('/') + image,
                                 image};
    for (const QString& candidate : candidates) {
        const QString path = QDir(stageRoot).filePath(candidate);
        if (QFileInfo(path).isFile())
            return QUrl::fromLocalFile(path).toString();
    }
    return {};
}

QString fomodDependencyText(const std::optional<FomodInstaller::Dependency>& dependency,
                            const QHash<QString, QString>& flags, const QString& gamePath,
                            bool* met) {
    if (!dependency) {
        if (met != nullptr)
            *met = true;
        return {};
    }
    QStringList unmet;
    const bool satisfied = FomodInstaller::evaluate(*dependency, flags, gamePath, &unmet);
    if (met != nullptr)
        *met = satisfied;
    return satisfied || unmet.isEmpty()
               ? QString{}
               : QStringLiteral("Requires %1").arg(unmet.join(QStringLiteral("; ")));
}

QVariantMap serializeFomod(const FomodInstaller::Module& module, const QString& basePath,
                           const QString& stageRoot, const QSet<QString>& selections,
                           const QString& gamePath) {
    const FomodEffectiveState state = computeFomodState(module, selections, gamePath);
    bool moduleMet = true;
    const QString moduleText =
        fomodDependencyText(module.moduleDependencies, state.flags, gamePath, &moduleMet);
    QVariantList steps;
    for (qsizetype stepIndex = 0; stepIndex < module.steps.size(); ++stepIndex) {
        const FomodInstaller::Step& step = module.steps.at(stepIndex);
        QVariantList groups;
        for (qsizetype groupIndex = 0; groupIndex < step.groups.size(); ++groupIndex) {
            const FomodInstaller::Group& group = step.groups.at(groupIndex);
            QVariantList plugins;
            for (qsizetype pluginIndex = 0; pluginIndex < group.plugins.size(); ++pluginIndex) {
                const FomodInstaller::Plugin& plugin = group.plugins.at(pluginIndex);
                bool depsMet = true;
                const QString depsText =
                    fomodDependencyText(plugin.dependencies, state.flags, gamePath, &depsMet);
                plugins.append(QVariantMap{
                    {"name", plugin.name},
                    {"description", plugin.description},
                    {"imageUrl", fomodImageUrl(stageRoot, basePath, plugin.image)},
                    {"typeName", plugin.typeName},
                    {"selected", selections.contains(FomodInstaller::pluginKey(
                                     static_cast<int>(stepIndex), static_cast<int>(groupIndex),
                                     static_cast<int>(pluginIndex)))},
                    {"locked", FomodInstaller::isLocked(group, plugin)},
                    {"usable", FomodInstaller::isUsable(plugin)},
                    {"dependenciesMet", depsMet},
                    {"dependencyText", depsText},
                    {"fileCount", plugin.files.size()},
                    {"stepIndex", static_cast<int>(stepIndex)},
                    {"groupIndex", static_cast<int>(groupIndex)},
                    {"pluginIndex", static_cast<int>(pluginIndex)}});
            }
            groups.append(QVariantMap{
                {"name", group.name},
                {"type", group.type},
                {"visible", state.visibleGroups.contains(
                                QStringLiteral("%1.%2").arg(stepIndex).arg(groupIndex))},
                {"stepIndex", static_cast<int>(stepIndex)},
                {"groupIndex", static_cast<int>(groupIndex)},
                {"plugins", plugins}});
        }
        steps.append(QVariantMap{{"name", step.name},
                                 {"visible", state.visibleSteps.contains(stepIndex)},
                                 {"stepIndex", static_cast<int>(stepIndex)},
                                 {"groups", groups}});
    }
    return {{"moduleName", module.name},
            {"moduleImageUrl", fomodImageUrl(stageRoot, basePath, module.image)},
            {"moduleDependenciesMet", moduleMet},
            {"moduleDependencyText", moduleText},
            {"steps", steps}};
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool findFomodConfig(const QStringList& files, QString* relativePath, QString* basePath) {
    QString best;
    bool bestInFomodFolder = false;
    for (const QString& rawFile : files) {
        QString file = QDir::fromNativeSeparators(rawFile);
        while (file.startsWith(QStringLiteral("./")))
            file.remove(0, 2);
        const QString folded = file.toCaseFolded();
        const QString fileName = QFileInfo(folded).fileName();
        if (fileName != QStringLiteral("moduleconfig.xml"))
            continue;
        const QString parent = QFileInfo(folded).path();
        const bool inFomodFolder = QFileInfo(parent).fileName() == QStringLiteral("fomod");
        if (best.isEmpty() || (inFomodFolder && !bestInFomodFolder) ||
            (inFomodFolder == bestInFomodFolder && file.size() < best.size())) {
            best = file;
            bestInFomodFolder = inFomodFolder;
        }
    }
    if (best.isEmpty())
        return false;
    if (relativePath != nullptr)
        *relativePath = best;
    if (basePath != nullptr) {
        const QString parent = QFileInfo(best).path();
        if (parent == QStringLiteral("."))
            *basePath = QString{};
        else if (QFileInfo(parent).fileName().compare(QStringLiteral("fomod"),
                                                      Qt::CaseInsensitive) == 0) {
            const QString grandParent = QFileInfo(parent).path();
            *basePath = grandParent == QStringLiteral(".") ? QString{} : grandParent;
        } else {
            *basePath = parent;
        }
    }
    return true;
}

std::optional<FomodInstaller::Module>
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
detectFomod(const QString& stageRoot, const QStringList& files, QString* basePath, QString* error) {
    QString relativePath;
    QString detectedBase;
    if (!findFomodConfig(files, &relativePath, &detectedBase))
        return std::nullopt;
    if (basePath != nullptr)
        *basePath = std::move(detectedBase);
    return FomodInstaller::parse(QDir(stageRoot).filePath(relativePath), error);
}

} // namespace

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
ModPackageService::InspectionResult ModPackageService::inspect(const QString& path,
                                                               const QString& stagePath) {
    InspectionResult result;
    result.sourcePath = QFileInfo(path).absoluteFilePath();
    const QFileInfo source(path);
    if (!source.exists() || source.isSymLink()) {
        result.preview = {
            {"error", QStringLiteral("The selected package is missing or is a symbolic link.")}};
        return result;
    }
    const QDir stage(stagePath);
    QString error;
    if (source.isDir()) {
        QDirIterator iterator(source.absoluteFilePath(), QDir::AllEntries | QDir::NoDotAndDotDot,
                              QDirIterator::Subdirectories);
        while (iterator.hasNext()) {
            const QString itemPath = iterator.next();
            const QFileInfo item(itemPath);
            const QString relative = QDir::fromNativeSeparators(
                QDir(source.absoluteFilePath()).relativeFilePath(itemPath));
            if (item.isSymLink() || (!item.isFile() && !item.isDir())) {
                result.preview = {
                    {"error",
                     QStringLiteral("The folder contains a symbolic link or unsupported file.")}};
                return result;
            }
            if (item.isDir())
                continue;
            if (!QDir().mkpath(QFileInfo(stage.filePath(relative)).absolutePath()) ||
                !QFile::copy(itemPath, stage.filePath(relative))) {
                result.preview = {
                    {"error", QStringLiteral("Could not copy the selected folder into staging.")}};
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
    result.rootFiles = result.files;
    result.stagedPath = stage.absolutePath();
    QString effectiveStage = stage.absolutePath();
    // Most Nexus archives wrap everything in one top folder; treat that
    // folder as the package root automatically (the folder picker remains
    // available to choose differently). An lml/ wrapper is not unwrapped:
    // detection on the root view is already correct there.
    const QString wrapper = singleTopFolderInternal(result.files);
    if (!wrapper.isEmpty() && wrapper.compare(QStringLiteral("lml"), Qt::CaseInsensitive) != 0) {
        QStringList stripped;
        const QString prefix = wrapper + QLatin1Char('/');
        for (const QString& file : result.files)
            if (file.startsWith(prefix))
                stripped.append(file.mid(prefix.size()));
        if (!stripped.isEmpty()) {
            result.selectedFolder = wrapper;
            effectiveStage = stage.filePath(wrapper);
            result.files = stripped;
        }
    }
    const QStringList& effectiveFiles = result.files;
    bool topAsi = false;
    bool topInstallXml = false;
    for (const QString& file : effectiveFiles) {
        if (!file.contains('/')) {
            topAsi |= file.endsWith(".asi", Qt::CaseInsensitive);
            topInstallXml |= file.compare("install.xml", Qt::CaseInsensitive) == 0;
        }
    }
    const bool lmlRoot = packageHasLmlRootInternal(effectiveFiles);
    const bool lmlEvidence = topInstallXml || lmlRoot;
    QString suggestion = suggestedPackageTargetInternal(effectiveFiles, topAsi, lmlEvidence);
    result.fomodModule =
        detectFomod(effectiveStage, effectiveFiles, &result.fomodBasePath, &result.fomodError);
    QString suggestedName = suggestedPackageNameInternal(effectiveFiles);
    if (result.fomodModule) {
        suggestion = QStringLiteral("FOMOD");
        if (!result.fomodModule->name.isEmpty())
            suggestedName = result.fomodModule->name;
    }
    result.preview = {
        {"error", QString{}},
        {"fomod", result.fomodModule
                      ? serializeFomod(*result.fomodModule, result.fomodBasePath, effectiveStage,
                                       FomodInstaller::defaultSelections(*result.fomodModule), {})
                      : QVariantMap{}},
        {"fomodError", result.fomodError},
        {"selectedFolder", result.selectedFolder},
        {"suggestedTarget", suggestion},
        {"suggestedName", suggestedName},
        {"candidateFolders", packageFoldersInternal(result.rootFiles)},
        {"lmlFolders", packageLmlFoldersInternal(effectiveFiles)},
        {"mixedLayout", packageHasMixedLayoutInternal(effectiveFiles)},
        {"files", effectiveFiles},
        {"sourceFiles", result.rootFiles},
        {"includedFiles", defaultIncludedFiles(effectiveFiles)},
        {"includedCount", defaultIncludedFiles(effectiveFiles).size()},
        {"count", effectiveFiles.size()}};
    return result;
}

ModPackageService::ImportResult ModPackageService::install(const ImportRequest& request) {
    const QString& gamePath = request.gamePath;
    const QString& staged = request.stagedPath;
    const QString& target = request.target;
    const QString& name = request.name;
    const QString& sourceName = request.sourceName;
    const QString& backup = request.backupPath;
    const bool hasLmlRoot = request.hasLmlRoot;
    const QString& lmlFolder = request.lmlFolder;
    const QStringList packageLmlFolders = request.lmlFolders;
    ImportResult result;
    if (request.includedFiles.isEmpty()) {
        result.error = "Include at least one package file before installing.";
        return result;
    }
    const QDir source(staged);
    if (target == QStringLiteral("PLUGIN")) {
        if (request.pluginRootPath.isEmpty() || QFileInfo::exists(request.pluginRootPath)) {
            result.error = "Could not reserve a folder in Satchel's plugin library.";
            return result;
        }
        QDir pluginRoot(request.pluginRootPath);
        const QDir payload(pluginRoot.filePath(QStringLiteral("payload")));
        if (!QDir().mkpath(payload.absolutePath())) {
            result.error = "Could not create the plugin library folder.";
            return result;
        }
        QStringList members;
        for (const QString& packageRelative : request.includedFiles) {
            if (!isSafeRelativePath(packageRelative) ||
                !isSafeStagedFile(staged, packageRelative)) {
                QDir(request.pluginRootPath).removeRecursively();
                result.error = "A selected plugin file is missing or unsafe.";
                return result;
            }
            const QString destination = payload.filePath(packageRelative);
            if (!QDir().mkpath(QFileInfo(destination).absolutePath()) ||
                !QFile::copy(source.filePath(packageRelative), destination)) {
                QDir(request.pluginRootPath).removeRecursively();
                result.error = "Could not copy the plugin files into Satchel's library.";
                return result;
            }
            members.append(QDir::fromNativeSeparators(packageRelative));
        }
        members.sort(Qt::CaseInsensitive);
        if (members.isEmpty()) {
            QDir(request.pluginRootPath).removeRecursively();
            result.error = "The plugin contains no source files.";
            return result;
        }
        const QString key =
            QStringLiteral("PLUGIN:") + QFileInfo(name.trimmed()).fileName().toCaseFolded();
        result.mod = {
            {"key", key},
            {"name", name},
            {"stem", name},
            {"sourceName", sourceName},
            {"type", "Plugin"},
            {"path", QStringLiteral("Plugin library · %1 source files").arg(members.size())},
            {"members", members},
            {"payloadPath", payload.absolutePath()},
            {"pluginRoot", pluginRoot.absolutePath()},
            {"pluginMappings", request.pluginMappings},
            {"pluginTargets", request.pluginTargets},
            {"pluginApplied", QVariantMap{}},
            {"components", QVariantList{}},
            {"enabled", false},
            {"state", "plugin"},
            {"canToggle", false},
            {"toggleHint",
             QStringLiteral("Plugins are applied to selected mods instead of enabled directly.")}};
        if (!request.sourceMetadata.isEmpty()) {
            QVariantMap nexusMetadata = request.sourceMetadata;
            nexusMetadata.remove("isUpdate");
            nexusMetadata.remove("updateModName");
            nexusMetadata.remove("updateTarget");
            const QString linkedModId = nexusMetadata.value("nexusLinkModId").toString();
            const QString linkedUrl = nexusMetadata.value("nexusLinkUrl").toString();
            nexusMetadata.remove("nexusLinkModId");
            nexusMetadata.remove("nexusLinkUrl");
            if (!linkedModId.isEmpty() && nexusMetadata.value("modId").toString().isEmpty()) {
                nexusMetadata.insert("modId", linkedModId);
                if (!linkedUrl.isEmpty())
                    nexusMetadata.insert("sourceUrl", linkedUrl);
                nexusMetadata.insert("associationSource", QStringLiteral("manual"));
            }
            result.mod.insert("nexus", nexusMetadata);
        }
        result.success = true;
        return result;
    }
    InstallPlan plan;
    QVariantList members;
    for (const QString& packageRelative : request.includedFiles) {
        if (!isSafeRelativePath(packageRelative)) {
            result.error = "The selected package file path is invalid.";
            return result;
        }
        const QString file = source.filePath(packageRelative);
        if (!isSafeStagedFile(staged, packageRelative)) {
            result.error = "A selected package file is missing or unsafe.";
            return result;
        }
        const QStringList destinations = packageDestinationsForTargetInternal(
            packageRelative, target, name, hasLmlRoot, lmlFolder, packageLmlFolders,
            request.fomodDestinations, request.fomodBasePath);
        for (const QString& destination : destinations) {
            plan.append({file, destination});
            members.append(destination);
        }
    }
    if (plan.isEmpty()) {
        result.error = "The package contains no installable files.";
        return result;
    }
    const QStringList lmlFolders = installedLmlFolders(members);
    if (!lmlFolders.isEmpty()) {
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
        const QDomNodeList mods = document.elementsByTagName("Mod");
        for (const QString& folder : lmlFolders) {
            const QString folderKey = folder.toCaseFolded();
            QDomElement registration;
            QList<QDomElement> duplicateRegistrations;
            for (int index = 0; index < mods.size(); ++index) {
                const QDomElement candidate = mods.at(index).toElement();
                if (lmlFolderKey(candidate.attribute("folder")) != folderKey)
                    continue;
                if (registration.isNull())
                    registration = candidate;
                else
                    duplicateRegistrations.append(candidate);
            }
            for (const QDomElement& duplicate : std::as_const(duplicateRegistrations))
                duplicate.parentNode().removeChild(duplicate);

            if (registration.isNull()) {
                registration = document.createElement("Mod");
                document.documentElement().appendChild(registration);
            }
            registration.setAttribute("folder", folder);
            QDomElement enabled;
            QList<QDomElement> duplicateEnabled;
            const QDomNodeList children = registration.childNodes();
            for (int index = 0; index < children.size(); ++index) {
                const QDomElement candidate = children.at(index).toElement();
                if (candidate.tagName() != QStringLiteral("Enabled"))
                    continue;
                if (enabled.isNull())
                    enabled = candidate;
                else
                    duplicateEnabled.append(candidate);
            }
            for (const QDomElement& duplicate : std::as_const(duplicateEnabled))
                registration.removeChild(duplicate);
            if (enabled.isNull()) {
                enabled = document.createElement("Enabled");
                registration.appendChild(enabled);
            } else {
                while (!enabled.firstChild().isNull())
                    enabled.removeChild(enabled.firstChild());
            }
            enabled.appendChild(document.createTextNode("true"));
        }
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
    QVariantList components;
    QStringList componentKeys;
    QStringList componentPaths;
    QStringList asiPaths;
    for (const QVariant& item : members) {
        const QString path = item.toString();
        if (!path.contains('/') && path.endsWith(".asi", Qt::CaseInsensitive) &&
            !asiPaths.contains(path, Qt::CaseInsensitive))
            asiPaths.append(path);
    }
    asiPaths.sort(Qt::CaseInsensitive);
    for (const QString& path : asiPaths) {
        const QString componentKey = "ASI:" + path.toCaseFolded();
        componentKeys.append(componentKey);
        componentPaths.append(path);
        components.append(QVariantMap{{"key", componentKey},
                                      {"type", "ASI"},
                                      {"path", path},
                                      {"enabled", true},
                                      {"state", "enabled"},
                                      {"canToggle", true},
                                      {"toggleHint", QString{}}});
    }
    for (const QString& folder : lmlFolders) {
        const QString path = "lml/" + folder;
        const QString componentKey = "LML:" + path.toCaseFolded();
        componentKeys.append(componentKey);
        componentPaths.append(path);
        components.append(QVariantMap{{"key", componentKey},
                                      {"type", "LML"},
                                      {"path", path},
                                      {"enabled", true},
                                      {"state", "enabled"},
                                      {"canToggle", true},
                                      {"toggleHint", QString{}}});
    }
    // Index game-root folders installed as-is (e.g. an NA/ folder next to an
    // lml/ folder) as their own components, so inventory and deletion see
    // them. A folder holding only config/logs stays a plain association.
    QStringList rootFolders;
    const bool hasDirectLmlMembers =
        std::any_of(members.cbegin(), members.cend(), [](const QVariant& member) {
            return ModComponents::isDirectLmlPath(member.toString());
        });
    if (!asiPaths.isEmpty() || !lmlFolders.isEmpty() || hasDirectLmlMembers) {
        QHash<QString, QString> folderNames;
        QSet<QString> foldersWithContent;
        for (const QVariant& item : members) {
            const QString path = item.toString();
            const QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
            if (parts.size() < 2 ||
                parts.constFirst().compare(QStringLiteral("lml"), Qt::CaseInsensitive) == 0)
                continue;
            const QString& folder = parts.constFirst();
            folderNames.insert(folder.toCaseFolded(), folder);
            const QString suffix = QFileInfo(path).suffix().toCaseFolded();
            if (suffix != QStringLiteral("ini") && suffix != QStringLiteral("log"))
                foldersWithContent.insert(folder.toCaseFolded());
        }
        for (const QString& key : std::as_const(foldersWithContent))
            rootFolders.append(folderNames.value(key));
        rootFolders.sort(Qt::CaseInsensitive);
    }
    for (const QString& folder : std::as_const(rootFolders)) {
        const QString componentKey = QStringLiteral("ROOT:") + folder.toCaseFolded();
        componentKeys.append(componentKey);
        componentPaths.append(folder);
        components.append(QVariantMap{{"key", componentKey},
                                      {"type", "ROOT"},
                                      {"path", folder},
                                      {"enabled", true},
                                      {"state", "enabled"},
                                      {"canToggle", false},
                                      {"toggleHint", QStringLiteral("Game-root folders have no "
                                                                    "enable or disable switch.")}});
    }
    // Direct lml/replace and lml/stream files have no LML mod registration,
    // but imported packages still own the exact files they installed. Track
    // each file so bundle Enable all / Disable all and deletion include it.
    QMap<QString, QString> directFiles;
    for (const QVariant& item : members) {
        const QString path = QDir::fromNativeSeparators(item.toString());
        if (!ModComponents::isDirectLmlPath(path))
            continue;
        const QString key =
            ModComponents::directLmlType(path) + QLatin1Char(':') + path.toCaseFolded();
        if (!directFiles.contains(key))
            directFiles.insert(key, path);
    }
    const int directFileCount = static_cast<int>(directFiles.size());
    for (auto it = directFiles.cbegin(); it != directFiles.cend(); ++it) {
        const QVariantMap component =
            ModComponents::makeDirectLmlComponent(it.value(), true, true, {});
        componentKeys.append(component.value("key").toString());
        componentPaths.append(it.value());
        components.append(component);
    }
    if (components.isEmpty()) {
        const QString path = target == "LML" ? "lml/" + name : firstPath;
        const QString componentKey = target + ":" + path.toCaseFolded();
        componentKeys.append(componentKey);
        componentPaths.append(path);
        components.append(QVariantMap{{"key", componentKey},
                                      {"type", target},
                                      {"path", path},
                                      {"enabled", true},
                                      {"state", "enabled"},
                                      {"canToggle", true},
                                      {"toggleHint", QString{}}});
    }
    QString identity = componentPaths.constFirst();
    if (components.size() > 1) {
        componentKeys.sort(Qt::CaseInsensitive);
        identity = componentKeys.join(QLatin1Char('|'));
    }
    const QString key =
        (components.size() > 1
             ? QStringLiteral("MIXED:")
             : components.constFirst().toMap().value("type").toString() + QLatin1Char(':')) +
        (components.size() > 1 ? identity : identity.toCaseFolded());
    const QString modType = components.size() > 1
                                ? QStringLiteral("Mixed")
                                : components.constFirst().toMap().value("type").toString();
    QStringList bundleParts;
    if (!asiPaths.isEmpty())
        bundleParts.append(QStringLiteral("%1 ASI").arg(asiPaths.size()));
    if (!lmlFolders.isEmpty())
        bundleParts.append(QStringLiteral("%1 LML").arg(lmlFolders.size()));
    if (!rootFolders.isEmpty())
        bundleParts.append(QStringLiteral("%1 root folder%2")
                               .arg(rootFolders.size())
                               .arg(rootFolders.size() == 1 ? QString{} : QStringLiteral("s")));
    if (directFileCount > 0)
        bundleParts.append(QStringLiteral("%1 direct LML file%2")
                               .arg(directFileCount)
                               .arg(directFileCount == 1 ? QString{} : QStringLiteral("s")));
    const QString bundleLabel = bundleParts.join(QStringLiteral(" · "));
    QString ini, log;
    for (const QVariant& item : members) {
        const QString path = item.toString();
        const QString suffix = QFileInfo(path).suffix().toCaseFolded();
        if (suffix == "ini" && ini.isEmpty())
            ini = path;
        if (suffix == "log" && log.isEmpty())
            log = path;
    }
    result.mod = {{"key", key},
                  {"name", name},
                  {"stem", name},
                  {"sourceName", sourceName},
                  {"bundleLabel", bundleLabel},
                  {"type", modType},
                  {"path", componentPaths.join(QStringLiteral("  |  "))},
                  {"components", components},
                  {"members", members},
                  {"iniPath", ini},
                  {"logPath", log},
                  {"ini", !ini.isEmpty()},
                  {"log", !log.isEmpty()},
                  {"enabled", true},
                  {"state", "enabled"},
                  {"canToggle", components.size() == 1},
                  {"toggleHint", QString{}}};
    if (!request.sourceMetadata.isEmpty()) {
        QVariantMap nexusMetadata = request.sourceMetadata;
        nexusMetadata.remove("isUpdate");
        nexusMetadata.remove("updateModName");
        nexusMetadata.remove("updateTarget");
        const QString linkedModId = nexusMetadata.value("nexusLinkModId").toString();
        const QString linkedUrl = nexusMetadata.value("nexusLinkUrl").toString();
        nexusMetadata.remove("nexusLinkModId");
        nexusMetadata.remove("nexusLinkUrl");
        if (!linkedModId.isEmpty() && nexusMetadata.value("modId").toString().isEmpty()) {
            nexusMetadata.insert("modId", linkedModId);
            if (!linkedUrl.isEmpty())
                nexusMetadata.insert("sourceUrl", linkedUrl);
            nexusMetadata.insert("associationSource", QStringLiteral("manual"));
        }
        result.mod.insert("nexus", nexusMetadata);
    }
    result.success = true;
    return result;
}

bool ModPackageService::hasLmlRoot(const QStringList& files) {
    return packageHasLmlRootInternal(files);
}
bool ModPackageService::hasRootAsi(const QStringList& files) {
    return packageHasRootAsiInternal(files);
}
int ModPackageService::lmlFolderCount(const QStringList& files) {
    return packageLmlFolderCountInternal(files);
}
bool ModPackageService::hasMixedLayout(const QStringList& files) {
    return packageHasMixedLayoutInternal(files);
}
QStringList ModPackageService::lmlFolders(const QStringList& files) {
    return packageLmlFoldersInternal(files);
}
QString ModPackageService::suggestedTarget(const QStringList& files, bool topAsi,
                                           bool lmlEvidence) {
    return suggestedPackageTargetInternal(files, topAsi, lmlEvidence);
}
QString ModPackageService::lmlFolder(const QStringList& files) {
    return packageLmlFolderInternal(files);
}
QString ModPackageService::firstFolder(const QStringList& files) {
    return firstPackageFolderInternal(files);
}
QStringList ModPackageService::folders(const QStringList& files) {
    return packageFoldersInternal(files);
}
QString ModPackageService::lmlFolderNameInPath(const QString& path) {
    return lmlFolderNameInPathInternal(path);
}
QString ModPackageService::suggestedName(const QStringList& files) {
    return suggestedPackageNameInternal(files);
}
QString ModPackageService::pathForTarget(const QString& file, const QString& target,
                                         bool hasLmlRoot, const QString& lmlFolder) {
    return packagePathForTargetInternal(file, target, hasLmlRoot, lmlFolder);
}
QStringList ModPackageService::destinationsForTarget(
    const QString& file, const QString& target, const QString& modName, bool hasLmlRoot,
    const QString& lmlFolder, const QStringList& lmlFolders,
    const QHash<QString, QString>& fomodDestinations, const QString& fomodBasePath) {
    return packageDestinationsForTargetInternal(file, target, modName, hasLmlRoot, lmlFolder,
                                                lmlFolders, fomodDestinations, fomodBasePath);
}

QString ModPackageService::beginInspection() {
    clearInspection();
    m_staging = std::make_unique<QTemporaryDir>();
    return m_staging->isValid() ? m_staging->path() : QString{};
}

void ModPackageService::acceptInspection(const InspectionResult& result) {
    if (!result.preview.value("error").toString().isEmpty()) {
        clearInspection();
        return;
    }
    m_packageStageRoot = result.stagedPath;
    m_stagedPackage = result.selectedFolder.isEmpty()
                          ? result.stagedPath
                          : QDir(result.stagedPath).filePath(result.selectedFolder);
    m_packageRootFiles = result.rootFiles.isEmpty() ? result.files : result.rootFiles;
    m_selectedPackageFolder = result.selectedFolder;
    m_selectedLmlFolder.clear();
    m_inspectedSourcePath = QDir::cleanPath(QDir::fromNativeSeparators(result.sourcePath));
    m_packageFiles = result.files;
    m_fomod = result.fomodModule;
    m_fomodBasePath = result.fomodBasePath;
    m_fomodError = result.fomodError;
    m_includedPackageFiles = defaultIncludedFiles(m_packageFiles);
    if (m_fomod) {
        m_fomodSelections = FomodInstaller::defaultSelections(*m_fomod);
        applyFomodSelections();
    } else {
        m_fomodSelections.clear();
        m_fomodDestinations.clear();
    }
}

void ModPackageService::clearInspection() {
    m_staging.reset();
    m_stagedPackage.clear();
    m_packageStageRoot.clear();
    m_selectedPackageFolder.clear();
    m_selectedLmlFolder.clear();
    m_inspectedSourcePath.clear();
    m_packageRootFiles.clear();
    m_packageFiles.clear();
    m_includedPackageFiles.clear();
    m_fomod.reset();
    m_fomodBasePath.clear();
    m_fomodError.clear();
    m_fomodSelections.clear();
    m_fomodDestinations.clear();
    m_cachedPreview.clear();
    m_cachedPreviewKey.clear();
}

bool ModPackageService::hasInspection() const {
    return m_staging != nullptr && m_staging->isValid() && !m_stagedPackage.isEmpty();
}

bool ModPackageService::matchesSource(const QString& sourcePath) const {
    return QDir::cleanPath(QDir::fromNativeSeparators(QFileInfo(sourcePath).absoluteFilePath())) ==
           m_inspectedSourcePath;
}

QString ModPackageService::stagedPackage() const { return m_stagedPackage; }
QString ModPackageService::packageRoot() const { return m_packageStageRoot; }
QString ModPackageService::selectedPackageFolder() const { return m_selectedPackageFolder; }
QString ModPackageService::selectedLmlFolder() const { return m_selectedLmlFolder; }
QStringList ModPackageService::packageRootFiles() const { return m_packageRootFiles; }
QStringList ModPackageService::packageFiles() const { return m_packageFiles; }
QStringList ModPackageService::includedPackageFiles() const { return m_includedPackageFiles; }

bool ModPackageService::setPackageFileIncluded(const QString& relativePath, bool included) {
    if (!hasInspection() || !isSafeRelativePath(relativePath) ||
        !m_packageFiles.contains(relativePath))
        return false;
    if (included) {
        if (!m_includedPackageFiles.contains(relativePath))
            m_includedPackageFiles.append(relativePath);
    } else {
        m_includedPackageFiles.removeAll(relativePath);
    }
    m_includedPackageFiles.sort(Qt::CaseInsensitive);
    return true;
}

bool ModPackageService::hasFomod() const { return m_fomod.has_value(); }

const QHash<QString, QString>& ModPackageService::fomodDestinations() const {
    return m_fomodDestinations;
}

QString ModPackageService::fomodBasePath() const { return m_fomodBasePath; }

void ModPackageService::applyFomodSelections() {
    if (!m_fomod)
        return;
    const FomodEffectiveState state = computeFomodState(*m_fomod, m_fomodSelections, {});
    m_fomodDestinations =
        resolveFomodFiles(*m_fomod, m_packageFiles, m_fomodBasePath, m_fomodSelections, state, {});
    m_includedPackageFiles = m_fomodDestinations.keys();
    m_includedPackageFiles.sort(Qt::CaseInsensitive);
}

QVariantMap ModPackageService::fomodPreview(const QString& gamePath) const {
    if (!m_fomod)
        return {};
    return serializeFomod(*m_fomod, m_fomodBasePath, m_packageStageRoot, m_fomodSelections,
                          gamePath);
}

bool ModPackageService::setFomodPluginSelected(int stepIndex, int groupIndex, int pluginIndex,
                                               bool selected) {
    if (!m_fomod || stepIndex < 0 || stepIndex >= m_fomod->steps.size())
        return false;
    const FomodInstaller::Step& step = m_fomod->steps.at(stepIndex);
    if (groupIndex < 0 || groupIndex >= step.groups.size())
        return false;
    const FomodInstaller::Group& group = step.groups.at(groupIndex);
    if (pluginIndex < 0 || pluginIndex >= group.plugins.size())
        return false;
    const FomodInstaller::Plugin& plugin = group.plugins.at(pluginIndex);
    if (!FomodInstaller::isUsable(plugin))
        return false;
    if (FomodInstaller::isLocked(group, plugin))
        selected = true;
    const QString key = FomodInstaller::pluginKey(stepIndex, groupIndex, pluginIndex);
    const bool radioGroup =
        group.type.compare(QStringLiteral("SelectExactlyOne"), Qt::CaseInsensitive) == 0 ||
        group.type.compare(QStringLiteral("SelectAtMostOne"), Qt::CaseInsensitive) == 0;
    if (selected && radioGroup) {
        for (qsizetype index = 0; index < group.plugins.size(); ++index)
            m_fomodSelections.remove(
                FomodInstaller::pluginKey(stepIndex, groupIndex, static_cast<int>(index)));
    }
    if (selected)
        m_fomodSelections.insert(key);
    else
        m_fomodSelections.remove(key);
    applyFomodSelections();
    return true;
}

bool ModPackageService::clearFomodGroup(int stepIndex, int groupIndex) {
    if (!m_fomod || stepIndex < 0 || stepIndex >= m_fomod->steps.size())
        return false;
    const FomodInstaller::Step& step = m_fomod->steps.at(stepIndex);
    if (groupIndex < 0 || groupIndex >= step.groups.size())
        return false;
    const FomodInstaller::Group& group = step.groups.at(groupIndex);
    for (qsizetype pluginIndex = 0; pluginIndex < group.plugins.size(); ++pluginIndex) {
        if (!FomodInstaller::isLocked(group, group.plugins.at(pluginIndex)))
            m_fomodSelections.remove(
                FomodInstaller::pluginKey(stepIndex, groupIndex, static_cast<int>(pluginIndex)));
    }
    applyFomodSelections();
    return true;
}

QVariantMap ModPackageService::readPackageText(const QString& relativePath) const {
    constexpr qint64 maxPreviewBytes = 512LL * 1024;
    if (!hasInspection() || !isSafeRelativePath(relativePath) ||
        !m_packageRootFiles.contains(relativePath))
        return {{"error", QStringLiteral("Choose a text file inside the inspected package.")}};
    const QString suffix = QFileInfo(relativePath).suffix().toCaseFolded();
    if (suffix != QStringLiteral("md") && suffix != QStringLiteral("txt"))
        return {{"error", QStringLiteral("Only .md and .txt files can be previewed.")}};
    if (!isSafeStagedFile(m_packageStageRoot, relativePath))
        return {{"error", QStringLiteral("That document is missing or unsafe to read.")}};
    const QFileInfo info(QDir(m_packageStageRoot).filePath(relativePath));
    if (info.size() > maxPreviewBytes)
        return {
            {"error", QStringLiteral("This document is larger than the 512 KiB preview limit.")}};
    QFile file(info.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly))
        return {{"error", QStringLiteral("Could not read this document.")}};
    const QByteArray bytes = file.read(maxPreviewBytes + 1);
    if (bytes.size() > maxPreviewBytes)
        return {
            {"error", QStringLiteral("This document is larger than the 512 KiB preview limit.")}};
    return {{"error", QString{}}, {"content", QString::fromUtf8(bytes)}};
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QVariantMap ModPackageService::inspectFolder(const QString& sourcePath,
                                             const QString& relativeFolder) {
    if (!hasInspection() || !matchesSource(sourcePath) || m_packageStageRoot.isEmpty())
        return {{"error", QStringLiteral("Inspect the archive again before choosing a folder.")}};

    QStringList selectedFiles;
    QString selectedStage = m_packageStageRoot;
    if (relativeFolder.isEmpty()) {
        selectedFiles = m_packageRootFiles;
        m_selectedPackageFolder.clear();
        m_selectedLmlFolder.clear();
    } else {
        if (!isSafeRelativePath(relativeFolder) ||
            !packageFoldersInternal(m_packageRootFiles).contains(relativeFolder))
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
        m_selectedLmlFolder.clear();
        if (QFileInfo(relativeFolder)
                .fileName()
                .compare(QStringLiteral("lml"), Qt::CaseInsensitive) == 0)
            m_selectedLmlFolder = firstPackageFolderInternal(selectedFiles);
        else if (QFileInfo(relativeFolder).path() != QStringLiteral(".") &&
                 QFileInfo(relativeFolder)
                         .path()
                         .section(QLatin1Char('/'), -1)
                         .compare(QStringLiteral("lml"), Qt::CaseInsensitive) == 0)
            m_selectedLmlFolder = QFileInfo(relativeFolder).fileName();
    }

    m_stagedPackage = selectedStage;
    m_packageFiles = selectedFiles;
    m_fomod = detectFomod(selectedStage, selectedFiles, &m_fomodBasePath, &m_fomodError);
    if (!m_fomod)
        m_fomodBasePath.clear();
    m_includedPackageFiles = defaultIncludedFiles(m_packageFiles);
    if (m_fomod) {
        m_fomodSelections = FomodInstaller::defaultSelections(*m_fomod);
        applyFomodSelections();
    } else {
        m_fomodSelections.clear();
        m_fomodDestinations.clear();
    }
    bool topAsi = false;
    bool topInstallXml = false;
    for (const QString& file : selectedFiles) {
        if (file.contains('/'))
            continue;
        topAsi |= file.endsWith(QStringLiteral(".asi"), Qt::CaseInsensitive);
        topInstallXml |= file.compare(QStringLiteral("install.xml"), Qt::CaseInsensitive) == 0;
    }
    const bool lmlRoot = packageHasLmlRootInternal(selectedFiles);
    const bool selectedFromLml = !lmlFolderNameInPathInternal(m_selectedPackageFolder).isEmpty() ||
                                 QFileInfo(m_selectedPackageFolder)
                                         .fileName()
                                         .compare(QStringLiteral("lml"), Qt::CaseInsensitive) == 0;
    const bool lmlEvidence = topInstallXml || lmlRoot || selectedFromLml;
    QString suggestion = suggestedPackageTargetInternal(selectedFiles, topAsi, lmlEvidence);
    if (m_fomod)
        suggestion = QStringLiteral("FOMOD");
    QString name = suggestedPackageNameInternal(selectedFiles);
    if (m_fomod && !m_fomod->name.isEmpty())
        name = m_fomod->name;
    if (name.isEmpty())
        name = lmlFolderNameInPathInternal(m_selectedPackageFolder);
    if (name.isEmpty())
        name = m_selectedLmlFolder;
    return {{"error", QString{}},
            {"fomod", fomodPreview({})},
            {"fomodError", m_fomodError},
            {"suggestedTarget", suggestion},
            {"suggestedName", name},
            {"candidateFolders", packageFoldersInternal(m_packageRootFiles)},
            {"lmlFolders", packageLmlFoldersInternal(selectedFiles)},
            {"mixedLayout", packageHasMixedLayoutInternal(selectedFiles)},
            {"selectedFolder", m_selectedPackageFolder},
            {"sourceFiles", m_packageRootFiles},
            {"includedFiles", m_includedPackageFiles},
            {"includedCount", m_includedPackageFiles.size()},
            {"files", selectedFiles},
            {"count", selectedFiles.size()}};
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QVariantMap ModPackageService::previewTarget(const QString& gamePath, const QString& target,
                                             const QString& modName) const {
    if (m_stagedPackage.isEmpty() || (target != "ASI" && target != "LML" && target != "MIXED" &&
                                      target != "FOMOD" && target != "PLUGIN"))
        return {{"error", QStringLiteral("Select a valid installation target first.")}};
    if (target == "FOMOD" && !m_fomod)
        return {{"error", QStringLiteral("This package has no FOMOD configuration.")}};
    const QStringList& includedFiles = m_includedPackageFiles;
    const QString folderName = QFileInfo(modName.trimmed()).fileName();
    if (folderName.isEmpty() || folderName == "." || folderName == "..")
        return {{"error", QStringLiteral("Enter a valid mod name.")}};
    if (target == QStringLiteral("PLUGIN")) {
        QVariantList resultFiles;
        for (const QString& file : includedFiles)
            resultFiles.append(QVariantMap{{"sourcePath", file}, {"path", file}});
        QVariantMap result{{"error", QString{}},
                           {"fomod", QVariantMap{}},
                           {"fomodError", QString{}},
                           {"suggestedTarget", QString{}},
                           {"suggestedName", suggestedPackageNameInternal(m_packageFiles)},
                           {"candidateFolders", packageFoldersInternal(m_packageRootFiles)},
                           {"lmlFolders", QStringList{}},
                           {"mixedLayout", false},
                           {"selectedFolder", m_selectedPackageFolder},
                           {"sourceFiles", m_packageRootFiles},
                           {"includedFiles", includedFiles},
                           {"includedCount", includedFiles.size()},
                           {"resultFiles", resultFiles},
                           {"conflicts", QVariantList{}},
                           {"files", m_packageFiles},
                           {"count", m_packageFiles.size()}};
        m_cachedPreview = result;
        m_cachedPreviewKey = target + QLatin1Char('|') + gamePath + QLatin1Char('|') +
                             m_stagedPackage + QLatin1Char('|') +
                             QString::number(qHash(includedFiles.join(QLatin1Char('\n'))));
        return result;
    }
    // The mod name only affects destinations for LML/MIXED targets; for
    // ASI/FOMOD the whole preview is name-independent, so repeated calls
    // while typing a name reuse the cached result instead of remapping
    // every file and restatting every destination per keystroke.
    const QString nameKey = (target == QStringLiteral("LML") || target == QStringLiteral("MIXED"))
                                ? folderName
                                : QString{};
    QStringList selectionKeys(m_fomodSelections.constBegin(), m_fomodSelections.constEnd());
    selectionKeys.sort();
    const QString cacheKey = target + QLatin1Char('|') + nameKey + QLatin1Char('|') + gamePath +
                             QLatin1Char('|') + m_stagedPackage + QLatin1Char('|') +
                             m_selectedPackageFolder + QLatin1Char('|') + m_selectedLmlFolder +
                             QLatin1Char('|') +
                             QString::number(qHash(includedFiles.join(QLatin1Char('\n')))) +
                             QLatin1Char('|') + selectionKeys.join(QLatin1Char(',')) +
                             QLatin1Char('|') + QString::number(m_packageFiles.size());
    if (!m_cachedPreview.isEmpty() && cacheKey == m_cachedPreviewKey)
        return m_cachedPreview;
    const QHash<QString, QString> fomodDestinations =
        target == QStringLiteral("FOMOD") && m_fomod
            ? resolveFomodFiles(*m_fomod, m_packageFiles, m_fomodBasePath, m_fomodSelections,
                                computeFomodState(*m_fomod, m_fomodSelections, gamePath), gamePath)
            : QHash<QString, QString>{};
    QVariantList resultFiles;
    const bool sourceHasLmlRoot = packageHasLmlRootInternal(m_packageFiles);
    const QStringList sourceLmlFolders = packageLmlFoldersInternal(m_packageFiles);
    for (const QString& file : m_packageFiles) {
        const QStringList destinations = packageDestinationsForTargetInternal(
            file, target, folderName, sourceHasLmlRoot, m_selectedLmlFolder, sourceLmlFolders,
            fomodDestinations, m_fomodBasePath);
        for (const QString& destination : destinations)
            resultFiles.append(QVariantMap{{"sourcePath", file}, {"path", destination}});
    }
    QVariantList conflicts;
    const bool hasLmlRoot = packageHasLmlRootInternal(includedFiles);
    const QStringList packageLmlFolders = packageLmlFoldersInternal(includedFiles);
    QSet<QString> installedLmlFolders;
    for (const QString& file : includedFiles) {
        const QStringList destinations = packageDestinationsForTargetInternal(
            file, target, folderName, hasLmlRoot, m_selectedLmlFolder, packageLmlFolders,
            fomodDestinations, m_fomodBasePath);
        for (const QString& destination : destinations) {
            if (QFileInfo::exists(QDir(gamePath).filePath(destination)))
                conflicts.append(destination);
            const QStringList parts = destination.split('/');
            if (parts.size() >= 3 && parts.constFirst().compare("lml", Qt::CaseInsensitive) == 0)
                installedLmlFolders.insert(parts.at(1));
        }
    }
    if (!installedLmlFolders.isEmpty()) {
        for (const QString& folder : std::as_const(installedLmlFolders)) {
            if (QFileInfo(QDir(gamePath).filePath("lml/" + folder)).exists())
                conflicts.append("lml/" + folder + "/ (folder already exists)");
        }
        if (QFileInfo::exists(QDir(gamePath).filePath("lml/mods.xml")))
            conflicts.append("lml/mods.xml (LML registration)");
    }
    QString previewError;
    if (target == QStringLiteral("FOMOD") && m_fomod) {
        const FomodEffectiveState state = computeFomodState(*m_fomod, m_fomodSelections, gamePath);
        for (qsizetype stepIndex = 0; stepIndex < m_fomod->steps.size() && previewError.isEmpty();
             ++stepIndex) {
            if (!state.visibleSteps.contains(stepIndex))
                continue;
            for (qsizetype groupIndex = 0; groupIndex < m_fomod->steps.at(stepIndex).groups.size();
                 ++groupIndex) {
                const FomodInstaller::Group& group =
                    m_fomod->steps.at(stepIndex).groups.at(groupIndex);
                const bool needsSelection = group.type.compare(QStringLiteral("SelectAtLeastOne"),
                                                               Qt::CaseInsensitive) == 0 ||
                                            group.type.compare(QStringLiteral("SelectExactlyOne"),
                                                               Qt::CaseInsensitive) == 0;
                if (!needsSelection || !state.visibleGroups.contains(
                                           QStringLiteral("%1.%2").arg(stepIndex).arg(groupIndex)))
                    continue;
                bool anySelected = false;
                for (qsizetype pluginIndex = 0; pluginIndex < group.plugins.size(); ++pluginIndex) {
                    if (FomodInstaller::isUsable(group.plugins.at(pluginIndex)) &&
                        m_fomodSelections.contains(FomodInstaller::pluginKey(
                            static_cast<int>(stepIndex), static_cast<int>(groupIndex),
                            static_cast<int>(pluginIndex)))) {
                        anySelected = true;
                        break;
                    }
                }
                if (!anySelected)
                    previewError =
                        QStringLiteral("Select at least one option in “%1”.")
                            .arg(group.name.isEmpty() ? QStringLiteral("this group") : group.name);
            }
        }
    }
    QVariantMap result{{"error", previewError},
                       {"fomod", m_fomod ? fomodPreview(gamePath) : QVariantMap{}},
                       {"fomodError", m_fomodError},
                       {"suggestedTarget", QString{}},
                       {"suggestedName", suggestedPackageNameInternal(m_packageFiles)},
                       {"candidateFolders", packageFoldersInternal(m_packageRootFiles)},
                       {"lmlFolders", packageLmlFoldersInternal(m_includedPackageFiles)},
                       {"mixedLayout", packageHasMixedLayoutInternal(includedFiles)},
                       {"selectedFolder", m_selectedPackageFolder},
                       {"sourceFiles", m_packageRootFiles},
                       {"includedFiles", includedFiles},
                       {"includedCount", includedFiles.size()},
                       {"resultFiles", resultFiles},
                       {"conflicts", conflicts},
                       {"files", m_packageFiles},
                       {"count", m_packageFiles.size()}};
    m_cachedPreview = result;
    m_cachedPreviewKey = cacheKey;
    return result;
}
