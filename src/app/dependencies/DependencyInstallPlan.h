#pragma once

#include <QList>
#include <QString>

enum class DependencyKind { OptiScaler, ScriptHook, LennyModLoader };

struct InstallFile {
    QString sourcePath;
    QString destinationPath;
};

using InstallPlan = QList<InstallFile>;
