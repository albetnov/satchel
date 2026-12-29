#pragma once

#include <cstdint>

#include <QList>
#include <QString>

enum class DependencyKind : std::uint8_t {
    OptiScaler,
    ScriptHook,
    LennyModLoader,
    UltimateAsiLoader
};
enum class GraphicsApi : std::uint8_t { Vulkan, DirectX };

struct InstallFile {
    QString sourcePath;
    QString destinationPath;
    bool removeOnly = false;
    bool makeDirectory = false;
};

using InstallPlan = QList<InstallFile>;
