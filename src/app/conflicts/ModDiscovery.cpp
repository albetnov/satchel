#include "ModDiscovery.h"

#include "../mods/LmlCatalog.h"

#include <QDir>
#include <QFileInfo>

namespace {
conflicts::Activation activation(const QString& state) {
    if (state == QLatin1String("enabled"))
        return conflicts::Activation::Enabled;
    if (state == QLatin1String("disabled"))
        return conflicts::Activation::Disabled;
    if (state == QLatin1String("unlisted"))
        return conflicts::Activation::Unlisted;
    return conflicts::Activation::Unknown;
}
} // namespace

void ModDiscovery::discover(const QString& gamePath, conflicts::ScanResult& result) {
    const QFileInfo rootInfo(gamePath);
    if (!rootInfo.isDir() || rootInfo.isSymLink()) {
        result.warnings.append(
            {"INVALID_DIRECTORY", "Game directory is not a readable directory.", gamePath, 0});
        return;
    }
    const QDir root(rootInfo.absoluteFilePath());
    const auto files = root.entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
    for (const auto& file : files) {
        if (file.isSymLink())
            continue;
        const QString name = file.fileName();
        const bool enabled = name.endsWith(".asi", Qt::CaseInsensitive);
        const bool disabled = name.endsWith(".asi.disabled", Qt::CaseInsensitive);
        if (enabled || disabled)
            result.sources.append(
                {QStringLiteral("asi:") + name.toCaseFolded(), file.absoluteFilePath(),
                 enabled ? conflicts::Activation::Enabled : conflicts::Activation::Disabled,
                 std::nullopt, false});
    }
    const QFileInfo lmlInfo(root.filePath("lml"));
    if (lmlInfo.isSymLink()) {
        result.warnings.append(
            {"SYMLINK", "LML directory is a symbolic link.", lmlInfo.absoluteFilePath(), 0});
        return;
    }
    if (!lmlInfo.isDir())
        return;
    const auto catalog = LmlCatalog::read(root.path());
    if (!catalog.readable)
        result.warnings.append(
            {"LML_CATALOG", catalog.errorHint, root.filePath("lml/mods.xml"), 0});
    const QDir lml(lmlInfo.absoluteFilePath());
    QStringList present;
    const auto folders = lml.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const auto& folder : folders) {
        if (folder.isSymLink()) {
            result.warnings.append(
                {"SYMLINK", "Skipped symbolic link.", folder.absoluteFilePath(), 0});
            continue;
        }
        const auto name = folder.fileName();
        present.append(name);
        if (name.compare("stream", Qt::CaseInsensitive) == 0 ||
            name.compare("replace", Qt::CaseInsensitive) == 0) {
            const bool stream = name.compare("stream", Qt::CaseInsensitive) == 0;
            result.sources.append(
                {stream ? QStringLiteral("legacy:stream") : QStringLiteral("legacy:replace"),
                 folder.absoluteFilePath(), conflicts::Activation::Enabled, std::nullopt, true});
            continue;
        }
        const auto entry = catalog.entryForFolder(name);
        const auto state = entry ? activation(entry->state)
                                 : (catalog.readable ? conflicts::Activation::Unlisted
                                                     : conflicts::Activation::Unknown);
        const QFileInfo manifest(QDir(folder.absoluteFilePath()).filePath("install.xml"));
        if (!manifest.exists() && !entry)
            continue;
        std::optional<int> priority;
        if (entry && entry->state != QLatin1String("unknown")) {
            for (qsizetype index = 0; index < catalog.entries.size(); ++index) {
                if (catalog.entries.at(index).folder.compare(name, Qt::CaseInsensitive) == 0) {
                    priority = static_cast<int>(index);
                    break;
                }
            }
        }
        result.sources.append({QStringLiteral("lml:") + name.toCaseFolded(),
                               folder.absoluteFilePath(), state, priority, false});
    }
    for (const auto& entry : catalog.missingEntries(present)) {
        result.sources.append({QStringLiteral("lml:") + entry.folder.toCaseFolded(),
                               lml.filePath(entry.folder), conflicts::Activation::Missing,
                               std::nullopt, false});
        result.warnings.append(
            {"MISSING_MOD", "Registered LML mod directory is missing.", entry.folder, 0});
    }
}
