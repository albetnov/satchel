#pragma once

#include "DependencyInstallPlan.h"

#include <QDir>
#include <QString>

#include <functional>

struct FileTransactionResult {
    bool success = false;
    bool recoveryComplete = true;
    QString error;
    QString backupPath;
};

// Injectable only to make filesystem failure paths deterministic in behavior tests.
struct FileTransactionOperations {
    std::function<bool(const QString&, const QString&)> copy;
    std::function<bool(const QString&)> remove;
    std::function<bool(const QString&)> makePath;
};

class FileTransaction final {
  public:
    static FileTransactionResult apply(const QDir& gameDirectory, const InstallPlan& plan,
                                       const QString& backupRoot,
                                       const FileTransactionOperations& operations = {});
};
