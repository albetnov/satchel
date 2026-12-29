#include "PackageLayout.h"

#include <QDir>
#include <QFileInfo>

#include <algorithm>

namespace {
bool isDefaultIgnoredDependencyFile(const QString& relativePath) {
    const QString normalized = QDir::fromNativeSeparators(relativePath);
    const QString suffix = QFileInfo(normalized).suffix().toCaseFolded();
    if (suffix == QStringLiteral("md") || suffix == QStringLiteral("pdf"))
        return true;
    return !normalized.contains('/') && (suffix.isEmpty() || suffix == QStringLiteral("txt"));
}
} // namespace

InstallPlan PackageLayout::createPlan(DependencyKind kind, const QStringList& extractedFiles,
                                      const QString& stagingPath, GraphicsApi graphicsApi,
                                      const QStringList& extractedDirectories, QString& error) {
    InstallPlan plan;
    for (const QString& relativePath : extractedFiles) {
        if (isDefaultIgnoredDependencyFile(relativePath))
            continue;
        QString destination;
        const QString fileName = QFileInfo(relativePath).fileName();
        switch (kind) {
        case DependencyKind::OptiScaler:
            if (fileName.startsWith("setup_", Qt::CaseInsensitive) ||
                fileName.endsWith(".bat", Qt::CaseInsensitive) ||
                fileName.endsWith(".sh", Qt::CaseInsensitive) ||
                fileName.endsWith(".sln", Qt::CaseInsensitive))
                continue;
            destination = relativePath;
            if (fileName.compare("OptiScaler.dll", Qt::CaseInsensitive) == 0)
                destination = graphicsApi == GraphicsApi::DirectX ? "dxgi.dll" : "OptiScaler.asi";
            break;
        case DependencyKind::ScriptHook:
            if (fileName.compare("ScriptHookRDR2.dll", Qt::CaseInsensitive) == 0) {
                destination = "ScriptHookRDR2.dll";
                break;
            }
            if (fileName.compare("dinput8.dll", Qt::CaseInsensitive) == 0) {
                destination = "dinput8.dll";
                break;
            }
            continue;
        case DependencyKind::LennyModLoader: {
            const QString prefixedPath = "/" + relativePath;
            const QString marker = "/ModLoader/";
            const qsizetype markerAt = prefixedPath.indexOf(marker, 0, Qt::CaseInsensitive);
            if (markerAt < 0)
                continue;
            destination = prefixedPath.mid(markerAt + marker.size());
            break;
        }
        case DependencyKind::UltimateAsiLoader:
            if (fileName.compare("dinput8.dll", Qt::CaseInsensitive) != 0)
                continue;
            destination = "dinput8.dll";
            break;
        }
        plan.append({stagingPath + "/" + relativePath, destination});
    }
    for (const QString& relativePath : extractedDirectories) {
        if (kind != DependencyKind::LennyModLoader)
            continue;
        const QString prefixedPath = "/" + relativePath;
        const QString marker = "/ModLoader/";
        const qsizetype markerAt = prefixedPath.indexOf(marker, 0, Qt::CaseInsensitive);
        if (markerAt < 0)
            continue;
        const QString destination = prefixedPath.mid(markerAt + marker.size());
        if (!destination.isEmpty())
            plan.append({{}, destination, false, true});
    }

    if (kind == DependencyKind::OptiScaler && graphicsApi == GraphicsApi::Vulkan && !plan.isEmpty())
        plan.append({stagingPath + "/OptiPatcher.asi", "plugins/OptiPatcher.asi"});
    InstallPlan unique;
    for (const InstallFile& file : plan) {
        const bool duplicate =
            std::any_of(unique.cbegin(), unique.cend(), [&](const InstallFile& existing) {
                return existing.destinationPath.compare(file.destinationPath,
                                                        Qt::CaseInsensitive) == 0;
            });
        if (!duplicate)
            unique.append(file);
    }
    if (!unique.isEmpty())
        return unique;
    switch (kind) {
    case DependencyKind::ScriptHook:
        error = "ScriptHookRDR2.dll was not found in the archive.";
        break;
    case DependencyKind::LennyModLoader:
        error = "The archive has no ModLoader folder.";
        break;
    case DependencyKind::OptiScaler:
        error = "No installable OptiScaler files were found.";
        break;
    case DependencyKind::UltimateAsiLoader:
        error = "dinput8.dll was not found in the archive.";
        break;
    }
    return {};
}
