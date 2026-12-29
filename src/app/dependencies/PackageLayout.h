#pragma once

#include "DependencyInstallPlan.h"

class PackageLayout final {
  public:
    static InstallPlan createPlan(DependencyKind kind, const QStringList& extractedFiles,
                                  const QString& stagingPath, GraphicsApi graphicsApi,
                                  const QStringList& extractedDirectories, QString& error);
};
