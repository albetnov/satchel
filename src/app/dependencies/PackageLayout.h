#pragma once

#include "DependencyInstallPlan.h"

class PackageLayout final {
  public:
    static InstallPlan createPlan(DependencyKind kind, const QStringList& extractedFiles,
                                  const QString& stagingPath, const QString& graphicsApi,
                                  QString& error);
};
