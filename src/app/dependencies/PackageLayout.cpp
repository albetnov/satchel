#include "PackageLayout.h"

#include <QFileInfo>

InstallPlan PackageLayout::createPlan(DependencyKind kind, const QStringList& extractedFiles,
                                      const QString& stagingPath, GraphicsApi graphicsApi,
                                      QString& error) {
    InstallPlan plan;
    for (const QString& relativePath : extractedFiles) {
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
            if (fileName.compare("ScriptHookRDR2.dll", Qt::CaseInsensitive) != 0)
                continue;
            destination = "ScriptHookRDR2.dll";
            break;
        case DependencyKind::LennyModLoader: {
            const QString prefixedPath = "/" + relativePath;
            const QString marker = "/ModLoader/";
            const qsizetype markerAt = prefixedPath.indexOf(marker, 0, Qt::CaseInsensitive);
            if (markerAt < 0)
                continue;
            destination = prefixedPath.mid(markerAt + marker.size());
            break;
        }
        }
        plan.append({stagingPath + "/" + relativePath, destination});
    }

    if (kind == DependencyKind::OptiScaler && graphicsApi == GraphicsApi::Vulkan && !plan.isEmpty())
        plan.append({stagingPath + "/OptiPatcher.asi", "plugins/OptiPatcher.asi"});
    if (!plan.isEmpty())
        return plan;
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
    }
    return {};
}
