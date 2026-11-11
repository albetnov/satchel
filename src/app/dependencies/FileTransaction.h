#pragma once

#include "DependencyInstallPlan.h"

#include <QDir>

class FileTransaction final {
  public:
    static bool apply(const QDir& gameDirectory, const InstallPlan& plan, const QString& backupRoot,
                      QString& error);
};
