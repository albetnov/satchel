#include "FileTransaction.h"

#include <QFile>
#include <QFileInfo>

namespace {
bool containsSymlink(const QDir& root, const QString& target) {
    const QString relativePath = root.relativeFilePath(target);
    QString currentPath = root.absolutePath();
    const QStringList parts = relativePath.split(QDir::separator(), Qt::SkipEmptyParts);
    for (const QString& part : parts) {
        currentPath = QDir(currentPath).filePath(part);
        if (QFileInfo(currentPath).isSymLink())
            return true;
    }
    return false;
}
} // namespace

bool FileTransaction::apply(const QDir& gameDirectory, const InstallPlan& plan,
                            const QString& backupRoot, QString& error) {
    struct Replacement {
        QString target;
        QString backup;
    };
    QList<Replacement> completed;
    const auto rollback = [&completed] {
        for (auto it = completed.crbegin(); it != completed.crend(); ++it) {
            QFile::remove(it->target);
            if (!it->backup.isEmpty())
                QFile::copy(it->backup, it->target);
        }
    };

    for (const InstallFile& file : plan) {
        const QString target =
            QDir::cleanPath(gameDirectory.absoluteFilePath(file.destinationPath));
        if (!target.startsWith(gameDirectory.absolutePath() + QDir::separator())) {
            error = "The package maps a file outside the game folder.";
            rollback();
            return false;
        }
        if (containsSymlink(gameDirectory, target)) {
            error =
                "An install path contains a symbolic link. Remove or replace it before installing.";
            rollback();
            return false;
        }
        const QFileInfo existing(target);
        QString backup;
        if (existing.exists()) {
            backup = backupRoot + "/" + gameDirectory.relativeFilePath(target);
            if (!QDir().mkpath(QFileInfo(backup).absolutePath()) || !QFile::copy(target, backup)) {
                error = "Could not back up an existing file. Installation stopped.";
                rollback();
                return false;
            }
            if (!QFile::remove(target)) {
                error = "Could not replace an existing file. Installation stopped.";
                rollback();
                return false;
            }
        }
        if (!QDir().mkpath(existing.absolutePath()) || !QFile::copy(file.sourcePath, target)) {
            QFile::remove(target);
            if (!backup.isEmpty())
                QFile::copy(backup, target);
            error = "A file could not be installed. Existing files were backed up to " + backupRoot;
            rollback();
            return false;
        }
        completed.append({target, backup});
    }
    return true;
}
