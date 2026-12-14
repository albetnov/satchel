#include "ModPackageService.h"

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
#include <QSet>
#include <QTemporaryDir>
#include <QUuid>
#include <algorithm>
#include <utility>

namespace {
bool isSafeRelativePath(const QString& path) {
    const QString normalized = QDir::fromNativeSeparators(path);
    const QString clean = QDir::cleanPath(normalized);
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
    return target.isFile() && QFileInfo(root.absolutePath()).canonicalFilePath().size() > 0 &&
           target.canonicalFilePath().startsWith(
               QFileInfo(root.absolutePath()).canonicalFilePath() + QDir::separator());
}

QString lmlFolderKey(const QString& folder) {
    QString normalized = QDir::fromNativeSeparators(folder.trimmed());
    while (normalized.startsWith(QStringLiteral("./")))
        normalized.remove(0, 2);
    return QFileInfo(normalized).fileName().toCaseFolded();
}

QStringList defaultIncludedFiles(const QStringList& files) {
    // Everything except documentation starts included, so preserve-layout
    // packages (e.g. an extra folder copied to the game root) install
    // completely; users can exclude individual files in the review tree.
    QStringList included;
    for (const QString& file : files) {
        const QString suffix = QFileInfo(file).suffix().toCaseFolded();
        if (suffix != QStringLiteral("md") && suffix != QStringLiteral("txt"))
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
        const QString suffix = QFileInfo(normalized).suffix().toCaseFolded();
        return suffix != QStringLiteral("md") && suffix != QStringLiteral("txt");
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
        if (!normalized.endsWith(QStringLiteral(".asi"), Qt::CaseInsensitive))
            continue;
        return QFileInfo(normalized).completeBaseName();
    }
    return packageLmlFolderInternal(files);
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

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QStringList packageDestinationsForTargetInternal(const QString& file, const QString& target,
                                                 const QString& modName, bool hasLmlRoot,
                                                 const QString& lmlFolder,
                                                 const QStringList& lmlFolders) {
    const QString relative = QDir::fromNativeSeparators(file);
    const QString firstLmlFolder = lmlFolders.isEmpty() ? QString{} : lmlFolders.constFirst();
    const bool multipleLmlFolders = lmlFolders.size() > 1;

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
        folders.insert(parts.at(1).toCaseFolded(), parts.at(1));
        folderKeys.insert(parts.at(1).toCaseFolded());
    }
    QStringList result;
    for (const QString& key : std::as_const(folderKeys))
        result.append(folders.value(key));
    result.sort(Qt::CaseInsensitive);
    return result;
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
    bool topAsi = false;
    bool topInstallXml = false;
    for (const QString& file : result.files) {
        if (!file.contains('/')) {
            topAsi |= file.endsWith(".asi", Qt::CaseInsensitive);
            topInstallXml |= file.compare("install.xml", Qt::CaseInsensitive) == 0;
        }
    }
    const bool lmlRoot = packageHasLmlRootInternal(result.files);
    const bool lmlEvidence = topInstallXml || lmlRoot;
    const QString suggestion = suggestedPackageTargetInternal(result.files, topAsi, lmlEvidence);
    result.stagedPath = stage.absolutePath();
    result.preview = {{"error", QString{}},
                      {"suggestedTarget", suggestion},
                      {"suggestedName", suggestedPackageNameInternal(result.files)},
                      {"candidateFolders", packageFoldersInternal(result.files)},
                      {"lmlFolders", packageLmlFoldersInternal(result.files)},
                      {"mixedLayout", packageHasMixedLayoutInternal(result.files)},
                      {"files", result.files},
                      {"sourceFiles", result.files},
                      {"includedFiles", defaultIncludedFiles(result.files)},
                      {"includedCount", defaultIncludedFiles(result.files).size()},
                      {"count", result.files.size()}};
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
            packageRelative, target, name, hasLmlRoot, lmlFolder, packageLmlFolders);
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
    if (!asiPaths.isEmpty() || !lmlFolders.isEmpty()) {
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
QStringList ModPackageService::destinationsForTarget(const QString& file, const QString& target,
                                                     const QString& modName, bool hasLmlRoot,
                                                     const QString& lmlFolder,
                                                     const QStringList& lmlFolders) {
    return packageDestinationsForTargetInternal(file, target, modName, hasLmlRoot, lmlFolder,
                                                lmlFolders);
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
    m_stagedPackage = result.stagedPath;
    m_packageStageRoot = result.stagedPath;
    m_packageRootFiles = result.files;
    m_selectedPackageFolder.clear();
    m_selectedLmlFolder.clear();
    m_inspectedSourcePath = QDir::cleanPath(QDir::fromNativeSeparators(result.sourcePath));
    m_packageFiles = result.files;
    m_includedPackageFiles = defaultIncludedFiles(m_packageFiles);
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
    m_includedPackageFiles = defaultIncludedFiles(m_packageFiles);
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
    const QString suggestion = suggestedPackageTargetInternal(selectedFiles, topAsi, lmlEvidence);
    QString name = suggestedPackageNameInternal(selectedFiles);
    if (name.isEmpty())
        name = lmlFolderNameInPathInternal(m_selectedPackageFolder);
    if (name.isEmpty())
        name = m_selectedLmlFolder;
    return {{"error", QString{}},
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
    if (m_stagedPackage.isEmpty() || (target != "ASI" && target != "LML" && target != "MIXED"))
        return {{"error", QStringLiteral("Select a valid installation target first.")}};
    const QStringList& includedFiles = m_includedPackageFiles;
    const QString folderName = QFileInfo(modName.trimmed()).fileName();
    if (folderName.isEmpty() || folderName == "." || folderName == "..")
        return {{"error", QStringLiteral("Enter a valid mod name.")}};
    QVariantList resultFiles;
    const bool sourceHasLmlRoot = packageHasLmlRootInternal(m_packageFiles);
    const QStringList sourceLmlFolders = packageLmlFoldersInternal(m_packageFiles);
    for (const QString& file : m_packageFiles) {
        const QStringList destinations = packageDestinationsForTargetInternal(
            file, target, folderName, sourceHasLmlRoot, m_selectedLmlFolder, sourceLmlFolders);
        for (const QString& destination : destinations)
            resultFiles.append(QVariantMap{{"sourcePath", file}, {"path", destination}});
    }
    QVariantList conflicts;
    const bool hasLmlRoot = packageHasLmlRootInternal(includedFiles);
    const QStringList packageLmlFolders = packageLmlFoldersInternal(includedFiles);
    QSet<QString> installedLmlFolders;
    for (const QString& file : includedFiles) {
        const QStringList destinations = packageDestinationsForTargetInternal(
            file, target, folderName, hasLmlRoot, m_selectedLmlFolder, packageLmlFolders);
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
    return {{"error", QString{}},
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
}
