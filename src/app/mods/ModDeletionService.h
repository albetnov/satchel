#pragma once

#include <QString>
#include <QStringList>
#include <QVariantMap>

class ModDeletionService final {
  public:
    struct Result {
        bool success = false;
        bool changed = false;
        bool targetRemoved = false;
        QString error;
        QString modKey;
        QString targetPath;
        QStringList removedFiles;
        QStringList removedFolders;
    };

    static Result remove(const QString& gamePath, const QString& type, const QString& targetPath,
                         const QStringList& selectedFiles, const QVariantMap& mod,
                         const QString& modKey);
};
