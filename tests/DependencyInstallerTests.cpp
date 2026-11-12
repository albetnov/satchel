#include "../src/app/dependencies/DependencyInstaller.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <archive.h>
#include <archive_entry.h>

class DependencyInstallerTests final : public QObject {
    Q_OBJECT
  private slots:
    void installsAsynchronouslyAndRejectsOverlappingWork() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString game = temp.filePath("game");
        QVERIFY(QDir().mkpath(game));
        QFile executable(game + "/RDR2.exe");
        QVERIFY(executable.open(QIODevice::WriteOnly));
        executable.close();

        const QString archivePath = temp.filePath("package.zip");
        archive* writer = archive_write_new();
        archive_write_set_format_zip(writer);
        QCOMPARE(archive_write_open_filename(writer, QFile::encodeName(archivePath).constData()),
                 ARCHIVE_OK);
        archive_entry* entry = archive_entry_new();
        archive_entry_set_pathname(entry, "ScriptHookRDR2.dll");
        archive_entry_set_size(entry, 3);
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        QCOMPARE(archive_write_header(writer, entry), ARCHIVE_OK);
        QCOMPARE(archive_write_data(writer, "dll", 3), 3);
        archive_entry_free(entry);
        QCOMPARE(archive_write_close(writer), ARCHIVE_OK);
        archive_write_free(writer);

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
        QFile installed(game + "/ScriptHookRDR2.dll");
        QVERIFY(installed.open(QIODevice::ReadOnly));
        QCOMPARE(installed.readAll(), QByteArray("dll"));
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
};

QTEST_GUILESS_MAIN(DependencyInstallerTests)
#include "DependencyInstallerTests.moc"
