#include "FileTransaction.h"

#include <QFile>
#include <QFileInfo>

namespace {
bool containsSymlink(const QDir& root, const QString& target) {
    QString currentPath = root.absolutePath();
    const QString relativePath = QDir::fromNativeSeparators(root.relativeFilePath(target));
    const QStringList parts = relativePath.split('/', Qt::SkipEmptyParts);
    for (const QString& part : parts) {
        currentPath = QDir(currentPath).filePath(part);
        if (QFileInfo(currentPath).isSymLink())
            return true;
    }
    return false;
}

FileTransactionOperations defaultOperations() {
    return {
        [](const QString& source, const QString& destination) {
            return QFile::copy(source, destination);
        },
        [](const QString& path) { return QFile::remove(path); },
        [](const QString& path) { return QDir().mkpath(path); },
    };
}
} // namespace

FileTransactionResult FileTransaction::apply(const QDir& gameDirectory, const InstallPlan& plan,
                                             const QString& backupRoot,
                                             const FileTransactionOperations& suppliedOperations) {
    struct Replacement {
        QString target;
        QString backup;
        bool directory = false;
    };
    FileTransactionOperations operations = suppliedOperations;
    const FileTransactionOperations defaults = defaultOperations();
    if (!operations.copy)
        operations.copy = defaults.copy;
    if (!operations.remove)
        operations.remove = defaults.remove;
    if (!operations.makePath)
        operations.makePath = defaults.makePath;

    FileTransactionResult result;
    QList<Replacement> changed;
    const auto rollback = [&] {
        bool recovered = true;
        for (auto it = changed.crbegin(); it != changed.crend(); ++it) {
            if (it->directory) {
                if (QFileInfo(it->target).isDir() && !QDir().rmdir(it->target))
                    recovered = false;
                continue;
            }
            const QFileInfo current(it->target);
            if (current.exists() && !operations.remove(it->target)) {
                recovered = false;
                continue;
            }
            if (!it->backup.isEmpty() && !operations.copy(it->backup, it->target))
                recovered = false;
        }
        result.recoveryComplete = recovered;
    };
    const auto fail = [&](const QString& message) {
        result.error = message;
        rollback();
        if (!result.recoveryComplete)
            result.error +=
                " Recovery was incomplete; the original files may remain in " + backupRoot + ".";
        return result;
    };

    const QString root = QDir::fromNativeSeparators(QDir::cleanPath(gameDirectory.absolutePath()));
    for (const InstallFile& file : plan) {
        const QString target = QDir::fromNativeSeparators(
            QDir::cleanPath(gameDirectory.absoluteFilePath(file.destinationPath)));
        if (!target.startsWith(root + '/'))
            return fail("The package maps a file outside the game folder.");
        if (containsSymlink(QDir(root), target))
            return fail("An install path contains a symbolic link. Remove or replace it before "
                        "installing.");

        const QFileInfo existing(target);
        if (file.makeDirectory) {
            if (existing.exists() && !existing.isDir())
                return fail("A directory install path conflicts with an existing file.");
            if (!operations.makePath(target))
                return fail("A directory could not be created.");
            if (!existing.exists())
                changed.append({target, {}, true});
            continue;
        }
        QString backup;
        if (existing.exists()) {
            backup = QDir::cleanPath(QDir(backupRoot)
                                         .absoluteFilePath(QDir::fromNativeSeparators(
                                             QDir(root).relativeFilePath(target))));
            if (!operations.makePath(QFileInfo(backup).absolutePath()) ||
                !operations.copy(target, backup))
                return fail("Could not back up an existing file. Installation stopped.");
            result.backupPath = backupRoot;
            if (!operations.remove(target))
                return fail("Could not replace an existing file. Installation stopped.");
            changed.append({target, backup});
        }
        if (file.removeOnly)
            continue;
        if (!operations.makePath(existing.absolutePath()) ||
            !operations.copy(file.sourcePath, target)) {
            if (backup.isEmpty())
                changed.append({target, {}});
            return fail(result.backupPath.isEmpty()
                            ? QStringLiteral("A file could not be installed.")
                            : "A file could not be installed. Existing files were backed up to " +
                                  backupRoot + ".");
        }
        if (backup.isEmpty())
            changed.append({target, {}});
    }
    result.success = true;
    return result;
}
