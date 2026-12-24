#include "../src/app/dependencies/FileTransaction.h"

#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

#include <filesystem>

namespace {
bool writeFile(const QString& path, const QByteArray& contents) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    return file.write(contents) == contents.size();
}

QByteArray readFile(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}
} // namespace

class FileTransactionTests final : public QObject {
    Q_OBJECT
  private slots:
    void replacesFilesAndReturnsBackupPath() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString game = temp.filePath("game");
        const QString backup = temp.filePath("backup");
        const QString source = temp.filePath("new.dll");
        QVERIFY(writeFile(game + "/existing.dll", "old"));
        QVERIFY(writeFile(source, "new"));

        const auto result = FileTransaction::apply(QDir(game), {{source, "existing.dll"}}, backup);
        QVERIFY(result.success);
        QVERIFY(result.recoveryComplete);
        QCOMPARE(result.backupPath, backup);
        QCOMPARE(readFile(game + "/existing.dll"), QByteArray("new"));
        QCOMPARE(readFile(backup + "/existing.dll"), QByteArray("old"));
    }

    void rollsBackEarlierReplacementOnInstallFailure() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString game = temp.filePath("game");
        const QString backup = temp.filePath("backup");
        const QString source = temp.filePath("new.dll");
        QVERIFY(writeFile(game + "/existing.dll", "old"));
        QVERIFY(writeFile(source, "new"));

        auto operations = FileTransactionOperations{};
        operations.copy = [](const QString& from, const QString& to) {
            if (from.endsWith("missing-source.dll"))
                return false;
            return QFile::copy(from, to);
        };
        const auto result = FileTransaction::apply(
            QDir(game),
            {{source, "existing.dll"}, {temp.filePath("missing-source.dll"), "second.dll"}}, backup,
            operations);
        QVERIFY(!result.success);
        QVERIFY(result.recoveryComplete);
        QVERIFY(!result.error.isEmpty());
        QCOMPARE(readFile(game + "/existing.dll"), QByteArray("old"));
        QVERIFY(!QFileInfo::exists(game + "/second.dll"));
    }

    void reportsIncompleteRecovery() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString game = temp.filePath("game");
        const QString backup = temp.filePath("backup");
        const QString source = temp.filePath("new.dll");
        QVERIFY(writeFile(game + "/existing.dll", "old"));
        QVERIFY(writeFile(source, "new"));

        bool installFailed = false;
        auto operations = FileTransactionOperations{};
        operations.copy = [&](const QString& from, const QString& to) {
            if (from == source) {
                installFailed = true;
                return false;
            }
            if (installFailed && from.startsWith(backup))
                return false;
            return QFile::copy(from, to);
        };
        const auto result =
            FileTransaction::apply(QDir(game), {{source, "existing.dll"}}, backup, operations);
        QVERIFY(!result.success);
        QVERIFY(!result.recoveryComplete);
        QVERIFY(result.error.contains("incomplete"));
        QVERIFY(QFileInfo::exists(backup + "/existing.dll"));
    }

    void rejectsTraversalAndSymlink() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString game = temp.filePath("game");
        const QString source = temp.filePath("new.dll");
        const QString outside = temp.filePath("outside");
        QVERIFY(writeFile(source, "new"));
        QVERIFY(writeFile(outside + "/target.dll", "untouched"));

        const auto traversal = FileTransaction::apply(
            QDir(game), {{source, "../outside/target.dll"}}, temp.filePath("backup"));
        QVERIFY(!traversal.success);
        QVERIFY(traversal.recoveryComplete);
        QCOMPARE(readFile(outside + "/target.dll"), QByteArray("untouched"));

        QVERIFY(QDir().mkpath(game));
        std::error_code symlinkError;
        std::filesystem::create_directory_symlink(
            QDir::toNativeSeparators(outside).toStdString(),
            QDir::toNativeSeparators(game + "/linked").toStdString(), symlinkError);
        if (symlinkError)
            QSKIP("Directory symlinks are unavailable");
        const auto linked = FileTransaction::apply(QDir(game), {{source, "linked/target.dll"}},
                                                   temp.filePath("backup2"));
        QVERIFY(!linked.success);
        QVERIFY(linked.error.contains("symbolic link"));
        QVERIFY(QFileInfo::exists(outside + "/target.dll"));
    }
};

QTEST_GUILESS_MAIN(FileTransactionTests)
#include "FileTransactionTests.moc"
