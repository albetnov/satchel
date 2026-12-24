#include "../src/app/dependencies/DependencyInstaller.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <archive.h>
#include <archive_entry.h>

namespace {
bool writeFile(const QString& path, const QByteArray& contents) {
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

bool writeZip(const QString& path, const QList<QPair<QString, QByteArray>>& entries) {
    archive* writer = archive_write_new();
    archive_write_set_format_zip(writer);
    const QByteArray encodedPath = QFile::encodeName(path);
    if (archive_write_open_filename(writer, encodedPath.constData()) != ARCHIVE_OK) {
        archive_write_free(writer);
        return false;
    }
    bool wrote = true;
    for (const auto& [name, contents] : entries) {
        archive_entry* entry = archive_entry_new();
        const QByteArray encodedName = name.toUtf8();
        archive_entry_set_pathname(entry, encodedName.constData());
        archive_entry_set_size(entry, contents.size());
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        wrote &=
            archive_write_header(writer, entry) == ARCHIVE_OK &&
            archive_write_data(writer, contents.constData(), contents.size()) == contents.size();
        archive_entry_free(entry);
    }
    const bool closed = archive_write_close(writer) == ARCHIVE_OK;
    archive_write_free(writer);
    return wrote && closed;
}

QByteArray readFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

QString createGame(QTemporaryDir& temp) {
    const QString game = temp.filePath("game");
    QDir().mkpath(game);
    writeFile(game + "/RDR2.exe", "exe");
    return game;
}

QString findBackup(const QString& root, const QByteArray& contents) {
    QDirIterator it(root, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        if (path.contains("/backups/") && readFile(path) == contents)
            return path;
    }
    return {};
}
} // namespace

class DependencyInstallerTests final : public QObject {
    Q_OBJECT
  private slots:
    void installsAsynchronouslyAndRejectsOverlappingWork() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString game = createGame(temp);

        const QString archivePath = temp.filePath("package.zip");
        QVERIFY(writeZip(archivePath, {{"ScriptHookRDR2.dll", "dll"}}));

        DependencyInstaller installer;
        QSignalSpy completed(&installer, &DependencyInstaller::installCompleted);
        QSignalSpy failed(&installer, &DependencyInstaller::installFailed);
        installer.installArchive(1, archivePath, game, "Vulkan");
        QVERIFY(installer.busy());
        QCOMPARE(installer.activeTool(), 1);
        QCOMPARE(installer.operationGamePath(), game);
        QCOMPARE(completed.count(), 0);
        installer.installArchive(2, archivePath, temp.filePath("other-game"), "Vulkan");
        QCOMPARE(installer.operationGamePath(), game);
        QTRY_COMPARE(completed.count(), 1);
        QCOMPARE(failed.count(), 0);
        QVERIFY(!installer.busy());
        QCOMPARE(installer.activeTool(), -1);
        QCOMPARE(readFile(game + "/ScriptHookRDR2.dll"), QByteArray("dll"));
    }

    void reportsWorkerFailureAndClearsBusy() {
        DependencyInstaller installer;
        QSignalSpy failed(&installer, &DependencyInstaller::installFailed);
        installer.installArchive(1, "missing.zip", "missing-game", "Vulkan");
        QVERIFY(installer.busy());
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(!installer.busy());
        QVERIFY(!installer.error().isEmpty());
    }

    void installsUltimateAsiLoaderAndBacksUpExistingLoader() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString game = createGame(temp);
        QVERIFY(writeFile(game + "/dinput8.dll", "old-loader"));

        const QString archivePath = temp.filePath("dinput8-x64.zip");
        QVERIFY(writeZip(archivePath, {{"dinput8.dll", "ultimate-asi-loader"},
                                       {"dinput8-x64.SHA512", "checksum"}}));

        DependencyInstaller installer;
        QSignalSpy completed(&installer, &DependencyInstaller::installCompleted);
        installer.installArchive(3, archivePath, game, "Vulkan");
        QTRY_COMPARE(completed.count(), 1);
        QCOMPARE(completed.takeFirst().at(0).toString(), QStringLiteral("Ultimate ASI Loader"));
        QCOMPARE(readFile(game + "/dinput8.dll"), QByteArray("ultimate-asi-loader"));
        QVERIFY(!QFileInfo::exists(game + "/dinput8-x64.SHA512"));
        QVERIFY(!QFileInfo::exists(game + "/dinput8-x64.zip"));
        const QString backup = findBackup(temp.path(), "old-loader");
        QVERIFY(!backup.isEmpty());
        QVERIFY(installer.installNotice().contains("ScriptHook V2"));
    }

    void scriptHookKeepsExistingDinput8Loader() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString game = createGame(temp);
        QVERIFY(writeFile(game + "/dinput8.dll", "ultimate-asi-loader"));

        const QString archivePath = temp.filePath("scripthook.zip");
        QVERIFY(writeZip(archivePath, {{"ScriptHookRDR2.dll", "scripthook"},
                                       {"dinput8.dll", "bundled-loader"}}));

        DependencyInstaller installer;
        QSignalSpy completed(&installer, &DependencyInstaller::installCompleted);
        installer.installArchive(1, archivePath, game, "Vulkan");
        QTRY_COMPARE(completed.count(), 1);
        QCOMPARE(readFile(game + "/ScriptHookRDR2.dll"), QByteArray("scripthook"));
        QCOMPARE(readFile(game + "/dinput8.dll"), QByteArray("ultimate-asi-loader"));
        QVERIFY(completed.takeFirst().at(1).toString().isEmpty());
        QVERIFY(installer.installNotice().contains("dinput8.dll"));
    }

    void scriptHookInstallsBundledLoaderWhenAbsent() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString game = createGame(temp);
        const QString archivePath = temp.filePath("scripthook.zip");
        QVERIFY(writeZip(archivePath, {{"ScriptHookRDR2.dll", "scripthook"},
                                       {"dinput8.dll", "bundled-loader"}}));

        DependencyInstaller installer;
        QSignalSpy completed(&installer, &DependencyInstaller::installCompleted);
        installer.installArchive(1, archivePath, game, "Vulkan");
        QTRY_COMPARE(completed.count(), 1);
        QCOMPARE(readFile(game + "/ScriptHookRDR2.dll"), QByteArray("scripthook"));
        QCOMPARE(readFile(game + "/dinput8.dll"), QByteArray("bundled-loader"));
        QVERIFY(installer.installNotice().isEmpty());
    }

    void ultimateAsiLoaderRejectsArchiveWithoutDinput8() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString game = createGame(temp);
        const QString archivePath = temp.filePath("other.zip");
        QVERIFY(writeZip(archivePath, {{"ScriptHookRDR2.dll", "scripthook"}}));

        DependencyInstaller installer;
        QSignalSpy failed(&installer, &DependencyInstaller::installFailed);
        installer.installArchive(3, archivePath, game, "Vulkan");
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(installer.error().contains("dinput8.dll"));
        QVERIFY(!QFileInfo::exists(game + "/dinput8.dll"));
    }

    void blocksVulkanOptiScalerAsiWithoutAsiLoader() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString game = createGame(temp);
        const QString archivePath = temp.filePath("optiscaler.zip");
        QVERIFY(writeZip(archivePath, {{"OptiScaler.dll", "scaler"},
                                       {"OptiScaler.ini", "[General]\nLoadAsiPlugins=false\n"}}));
        const QString patcherPath = temp.filePath("OptiPatcher.asi");
        QVERIFY(writeFile(patcherPath, "patcher"));

        DependencyInstaller installer;
        QSignalSpy failed(&installer, &DependencyInstaller::installFailed);
        installer.installArchive(0, archivePath, game, "Vulkan", {}, patcherPath);
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(installer.error().contains("ASI loader"));
        QVERIFY(!QFileInfo::exists(game + "/OptiScaler.asi"));
        QVERIFY(!QFileInfo::exists(game + "/plugins/OptiPatcher.asi"));
    }

    void installsVulkanOptiScalerWhenAsiLoaderPresent() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString game = createGame(temp);
        QVERIFY(writeFile(game + "/dinput8.dll", "ultimate-asi-loader"));
        const QString archivePath = temp.filePath("optiscaler.zip");
        QVERIFY(writeZip(archivePath, {{"OptiScaler.dll", "scaler"},
                                       {"OptiScaler.ini", "[General]\nLoadAsiPlugins=false\n"}}));
        const QString patcherPath = temp.filePath("OptiPatcher.asi");
        QVERIFY(writeFile(patcherPath, "patcher"));

        DependencyInstaller installer;
        QSignalSpy completed(&installer, &DependencyInstaller::installCompleted);
        installer.installArchive(0, archivePath, game, "Vulkan", {}, patcherPath);
        QTRY_COMPARE(completed.count(), 1);
        QCOMPARE(readFile(game + "/OptiScaler.asi"), QByteArray("scaler"));
        QCOMPARE(readFile(game + "/plugins/OptiPatcher.asi"), QByteArray("patcher"));
        QVERIFY(readFile(game + "/OptiScaler.ini").contains("LoadAsiPlugins=true"));
    }

    void scriptHookBundledLoaderSatisfiesVulkanOptiScaler() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString game = createGame(temp);

        const QString scriptHookArchive = temp.filePath("scripthook.zip");
        QVERIFY(writeZip(scriptHookArchive, {{"ScriptHookRDR2.dll", "scripthook"},
                                             {"dinput8.dll", "bundled-loader"}}));
        DependencyInstaller installer;
        QSignalSpy completed(&installer, &DependencyInstaller::installCompleted);
        installer.installArchive(1, scriptHookArchive, game, "Vulkan");
        QTRY_COMPARE(completed.count(), 1);
        QCOMPARE(readFile(game + "/dinput8.dll"), QByteArray("bundled-loader"));

        const QString optiScalerArchive = temp.filePath("optiscaler.zip");
        QVERIFY(
            writeZip(optiScalerArchive, {{"OptiScaler.dll", "scaler"},
                                         {"OptiScaler.ini", "[General]\nLoadAsiPlugins=false\n"}}));
        const QString patcherPath = temp.filePath("OptiPatcher.asi");
        QVERIFY(writeFile(patcherPath, "patcher"));

        installer.installArchive(0, optiScalerArchive, game, "Vulkan", {}, patcherPath);
        QTRY_COMPARE(completed.count(), 2);
        QCOMPARE(readFile(game + "/dinput8.dll"), QByteArray("bundled-loader"));
        QCOMPARE(readFile(game + "/OptiScaler.asi"), QByteArray("scaler"));
        QCOMPARE(readFile(game + "/plugins/OptiPatcher.asi"), QByteArray("patcher"));
        QVERIFY(readFile(game + "/OptiScaler.ini").contains("LoadAsiPlugins=true"));
    }

    void acceptsUppercaseDinput8LoaderForVulkanOptiScaler() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString game = createGame(temp);
        QVERIFY(writeFile(game + "/DINPUT8.DLL", "bundled-loader"));
        const QString archivePath = temp.filePath("optiscaler.zip");
        QVERIFY(writeZip(archivePath, {{"OptiScaler.dll", "scaler"},
                                       {"OptiScaler.ini", "[General]\nLoadAsiPlugins=false\n"}}));
        const QString patcherPath = temp.filePath("OptiPatcher.asi");
        QVERIFY(writeFile(patcherPath, "patcher"));

        DependencyInstaller installer;
        QSignalSpy completed(&installer, &DependencyInstaller::installCompleted);
        installer.installArchive(0, archivePath, game, "Vulkan", {}, patcherPath);
        QTRY_COMPARE(completed.count(), 1);
        QCOMPARE(readFile(game + "/DINPUT8.DLL"), QByteArray("bundled-loader"));
        QCOMPARE(readFile(game + "/OptiScaler.asi"), QByteArray("scaler"));
    }

    void allowsDirectXOptiScalerWithoutAsiLoader() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString game = createGame(temp);
        const QString archivePath = temp.filePath("optiscaler.zip");
        QVERIFY(writeZip(archivePath, {{"OptiScaler.dll", "scaler"},
                                       {"OptiScaler.ini", "[General]\nLoadAsiPlugins=false\n"}}));

        DependencyInstaller installer;
        QSignalSpy completed(&installer, &DependencyInstaller::installCompleted);
        installer.installArchive(0, archivePath, game, "DirectX");
        QTRY_COMPARE(completed.count(), 1);
        QCOMPARE(readFile(game + "/dxgi.dll"), QByteArray("scaler"));
        QVERIFY(!QFileInfo::exists(game + "/OptiScaler.asi"));
    }
};

QTEST_GUILESS_MAIN(DependencyInstallerTests)
#include "DependencyInstallerTests.moc"
