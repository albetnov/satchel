#include "../src/app/nexus/NexusModsController.h"

#include "../src/app/nexus/DownloadLibraryStore.h"
#include "../src/app/nexus/NexusSaveMetadata.h"
#include "../src/app/storage/AppDatabase.h"

#include "FakeSecretStore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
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

bool writeStoredZip(const QString& path, const QStringList& entryNames) {
    struct archive* writer = archive_write_new();
    archive_write_set_format_zip(writer);
    const QByteArray encodedPath = QFile::encodeName(path);
    if (archive_write_open_filename(writer, encodedPath.constData()) != ARCHIVE_OK) {
        archive_write_free(writer);
        return false;
    }
    bool wrote = true;
    for (const QString& name : entryNames) {
        const QByteArray data("sample");
        struct archive_entry* entry = archive_entry_new();
        const QByteArray encodedName = name.toUtf8();
        archive_entry_set_pathname(entry, encodedName.constData());
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        archive_entry_set_size(entry, data.size());
        wrote &= archive_write_header(writer, entry) == ARCHIVE_OK &&
                 archive_write_data(writer, data.constData(), data.size()) == data.size();
        archive_entry_free(entry);
    }
    const bool closed = archive_write_close(writer) == ARCHIVE_OK;
    archive_write_free(writer);
    return wrote && closed;
}

struct Fixture {
    QTemporaryDir root;
    QString libraryDir;
    QString settingsPath;
    AppDatabase database{root.filePath("satchel.sqlite")};
    FakeSecretStore secretStore;

    bool create() {
        if (!root.isValid())
            return false;
        if (!database.open())
            return false;
        libraryDir = root.filePath("library");
        settingsPath = root.filePath("settings.ini");
        qputenv("SATCHEL_DOWNLOAD_LIBRARY_DIR", libraryDir.toUtf8());
        if (!QDir().mkpath(libraryDir))
            return false;
        if (!writeFile(libraryDir + "/SampleMod.zip", "archive-bytes"))
            return false;
        const QVariantList entries{
            QVariantMap{{"id", "entry-1"},
                        {"path", "SampleMod.zip"},
                        {"fileName", "SampleMod.zip"},
                        {"version", "1.2"},
                        {"fileGroupName", "Main Files"},
                        {"modId", "123"},
                        {"fileId", "456"},
                        {"versionId", "789"},
                        {"uploadedAt", "2026-01-01T00:00:00Z"},
                        {"sourceUrl", "https://www.nexusmods.com/reddeadredemption2/mods/123"},
                        {"purpose", "mod"},
                        {"state", "downloaded"},
                        {"error", ""},
                        {"sizeBytes", 999},
                        {"scriptHook", false},
                        {"downloadedAt", "2026-02-01T10:00:00Z"}},
            QVariantMap{{"id", "entry-2"},
                        {"path", ""},
                        {"fileName", "BrokenMod.zip"},
                        {"name", "BrokenMod"},
                        {"version", "2.0"},
                        {"fileGroupName", "Main Files"},
                        {"modId", "124"},
                        {"fileId", "457"},
                        {"versionId", "790"},
                        {"sourceUrl", "https://www.nexusmods.com/reddeadredemption2/mods/124"},
                        {"purpose", "mod"},
                        {"state", "failed"},
                        {"error", "Nexus Mods is temporarily unavailable."},
                        {"sizeBytes", 0},
                        {"scriptHook", false},
                        {"downloadedAt", "2026-02-02T10:00:00Z"}}};
        return secretStore.write(SecretKeys::nexusApiKey(), QStringLiteral("test-key")) &&
               DownloadLibraryStore(database).save(entries);
    }
};
} // namespace

class NexusDownloadManagerTests final : public QObject {
    Q_OBJECT

  private slots:
    void libraryLoadsAndReportsFiles() {
        Fixture fixture;
        QVERIFY(fixture.create());
        NexusModsController controller(fixture.settingsPath, fixture.database, &fixture.secretStore);
        const QVariantList library = controller.downloadLibrary();
        QCOMPARE(library.size(), 2);
        const QVariantMap downloaded = library.at(0).toMap();
        QVERIFY(downloaded.value("exists").toBool());
        QCOMPARE(downloaded.value("sizeBytes").toLongLong(),
                 QFileInfo(fixture.libraryDir + "/SampleMod.zip").size());
        QVERIFY(!library.at(1).toMap().value("exists").toBool());
    }

    void reviewEmitsPackageReadyWithLibraryPath() {
        Fixture fixture;
        QVERIFY(fixture.create());
        NexusModsController controller(fixture.settingsPath, fixture.database, &fixture.secretStore);
        QSignalSpy ready(&controller, &NexusModsController::packageReady);
        controller.reviewLibraryDownload(QStringLiteral("entry-1"));
        QCOMPARE(ready.count(), 1);
        const QList<QVariant> arguments = ready.takeFirst();
        QCOMPARE(arguments.at(0).toString(), fixture.libraryDir + "/SampleMod.zip");
        const QVariantMap metadata = arguments.at(1).toMap();
        QCOMPARE(metadata.value("libraryId").toString(), QStringLiteral("entry-1"));
        QCOMPARE(metadata.value("modId").toString(), QStringLiteral("123"));
        QCOMPARE(metadata.value("versionId").toString(), QStringLiteral("789"));
    }

    void deleteRemovesFileAndPersists() {
        Fixture fixture;
        QVERIFY(fixture.create());
        {
            NexusModsController controller(fixture.settingsPath, fixture.database, &fixture.secretStore);
            QVERIFY(controller.deleteLibraryDownload(QStringLiteral("entry-1")));
            QVERIFY(!QFileInfo::exists(fixture.libraryDir + "/SampleMod.zip"));
        }
        NexusModsController restored(fixture.settingsPath, fixture.database, &fixture.secretStore);
        QCOMPARE(restored.downloadLibrary().size(), 1);
        QCOMPARE(restored.downloadLibrary().constFirst().toMap().value("id").toString(),
                 QStringLiteral("entry-2"));
    }

    void retryFailedEntryEnqueuesThenCancelRecordsFailure() {
        Fixture fixture;
        QVERIFY(fixture.create());
        NexusModsController controller(fixture.settingsPath, fixture.database, &fixture.secretStore);
        controller.retryLibraryDownload(QStringLiteral("entry-2"));
        QCOMPARE(controller.downloadQueue().size(), 1);
        const QVariantMap queued = controller.downloadQueue().constFirst().toMap();
        QCOMPARE(queued.value("name").toString(), QStringLiteral("BrokenMod.zip"));
        QVERIFY(queued.value("state").toString() == QStringLiteral("downloading") ||
                queued.value("state").toString() == QStringLiteral("preparing"));

        controller.cancelDownload();
        QVERIFY(controller.downloadQueue().isEmpty());
        bool foundCancelled = false;
        for (const QVariant& value : controller.downloadLibrary()) {
            const QVariantMap entry = value.toMap();
            if (entry.value("fileName").toString() == QStringLiteral("BrokenMod.zip") &&
                entry.value("state").toString() == QStringLiteral("failed")) {
                foundCancelled = true;
                QVERIFY(entry.value("error").toString().contains(QStringLiteral("cancelled"),
                                                                 Qt::CaseInsensitive));
                QVERIFY(entry.value("id").toString() != QStringLiteral("entry-2"));
            }
        }
        QVERIFY(foundCancelled);
    }

    void nexusLinkInfoRejectsInvalidLinksWithoutNetwork() {
        Fixture fixture;
        QVERIFY(fixture.create());
        NexusModsController controller(fixture.settingsPath, fixture.database, &fixture.secretStore);
        controller.fetchNexusLinkInfo(
            QStringLiteral("https://example.com/reddeadredemption2/mods/12"));
        QVERIFY(!controller.nexusLinkError().isEmpty());
        QVERIFY(!controller.nexusLinkLoading());
        QVERIFY(controller.nexusLinkInfo().isEmpty());
        controller.fetchNexusLinkInfo(
            QStringLiteral("https://www.nexusmods.com/reddeadredemption2/mods/abc"));
        QVERIFY(!controller.nexusLinkError().isEmpty());
        controller.fetchNexusLinkInfo(QStringLiteral(""));
        QVERIFY(controller.nexusLinkError().isEmpty());
        QVERIFY(controller.nexusLinkInfo().isEmpty());

        controller.fetchNexusLinkSuggestions(QStringLiteral("   "));
        QVERIFY(!controller.nexusLinkSuggestionsLoading());
        QVERIFY(!controller.nexusLinkSuggestionsSearched());
        QVERIFY(controller.nexusLinkSuggestions().isEmpty());
        QVERIFY(controller.nexusLinkSuggestionsError().isEmpty());
    }

    void coldNxmLinkStartsDownloadWithoutWaitingJob() {
        Fixture fixture;
        QVERIFY(fixture.create());
        NexusModsController controller(fixture.settingsPath, fixture.database, &fixture.secretStore);
        QSignalSpy handled(&controller, &NexusModsController::nxmLinkHandled);
        const QString url =
            QStringLiteral("nxm://reddeadredemption2/mods/555/files/777?key=abc&expires=%1")
                .arg(QDateTime::currentSecsSinceEpoch() + 3600);
        QVERIFY(controller.handleNxmUrl(url));
        QVERIFY(controller.downloadActive());
        QCOMPARE(controller.downloadQueue().size(), 1);
        const QVariantMap active = controller.downloadQueue().constFirst().toMap();
        QCOMPARE(active.value("name").toString(), QStringLiteral("Nexus mod 555"));
        QVERIFY(active.value("state").toString() == QStringLiteral("downloading") ||
                active.value("state").toString() == QStringLiteral("preparing"));
        QCOMPARE(handled.count(), 1);
        QVERIFY(handled.takeFirst().at(0).toString().contains(QStringLiteral("starting"),
                                                              Qt::CaseInsensitive));

        // The same browser click again must not start a second download.
        QVERIFY(controller.handleNxmUrl(url));
        QCOMPARE(controller.downloadQueue().size(), 1);

        controller.cancelDownload();
        QVERIFY(controller.downloadQueue().isEmpty());
        QString failedEntryId;
        for (const QVariant& value : controller.downloadLibrary()) {
            const QVariantMap entry = value.toMap();
            if (entry.value("modId").toString() == QStringLiteral("555") &&
                entry.value("state").toString() == QStringLiteral("failed")) {
                failedEntryId = entry.value("id").toString();
                QCOMPARE(entry.value("versionId").toString(), QStringLiteral("777"));
            }
        }
        QVERIFY(!failedEntryId.isEmpty());

        // Retrying the failed entry works even though the browser link did
        // not provide a file group ID.
        controller.retryLibraryDownload(failedEntryId);
        QCOMPARE(controller.downloadQueue().size(), 1);
        controller.cancelDownload();
        QVERIFY(controller.downloadQueue().isEmpty());
    }

    void coldNxmLinkSkipsAlreadyDownloadedFile() {
        Fixture fixture;
        QVERIFY(fixture.create());
        NexusModsController controller(fixture.settingsPath, fixture.database, &fixture.secretStore);
        QSignalSpy notice(&controller, &NexusModsController::downloadNotice);
        QSignalSpy handled(&controller, &NexusModsController::nxmLinkHandled);
        const QString url =
            QStringLiteral("nxm://reddeadredemption2/mods/123/files/789?key=abc&expires=%1")
                .arg(QDateTime::currentSecsSinceEpoch() + 3600);
        QVERIFY(controller.handleNxmUrl(url));
        QVERIFY(!controller.downloadActive());
        QVERIFY(controller.downloadQueue().isEmpty());
        QCOMPARE(controller.downloadLibrary().size(), 2);
        QCOMPARE(handled.count(), 0);
        QCOMPARE(notice.count(), 1);
        const QList<QVariant> noticeArgs = notice.takeFirst();
        QVERIFY(noticeArgs.at(0).toString().contains(QStringLiteral("already downloaded"),
                                                     Qt::CaseInsensitive));
        QCOMPARE(noticeArgs.at(1).toString(), QStringLiteral("entry-1"));
    }

    void coldNxmLinkQueuesBehindActiveDownload() {
        Fixture fixture;
        QVERIFY(fixture.create());
        NexusModsController controller(fixture.settingsPath, fixture.database, &fixture.secretStore);
        const qint64 expires = QDateTime::currentSecsSinceEpoch() + 3600;
        QVERIFY(controller.handleNxmUrl(
            QStringLiteral("nxm://reddeadredemption2/mods/555/files/777?key=abc&expires=%1")
                .arg(expires)));
        QSignalSpy handled(&controller, &NexusModsController::nxmLinkHandled);
        QVERIFY(controller.handleNxmUrl(
            QStringLiteral("nxm://reddeadredemption2/mods/556/files/778?key=def&expires=%1")
                .arg(expires)));
        QCOMPARE(controller.downloadQueue().size(), 2);
        QCOMPARE(controller.downloadQueue().at(1).toMap().value("state").toString(),
                 QStringLiteral("queued"));
        QCOMPARE(handled.count(), 1);
        QVERIFY(handled.takeFirst().at(0).toString().contains(QStringLiteral("queued"),
                                                              Qt::CaseInsensitive));

        controller.cancelDownload();
        QCOMPARE(controller.downloadQueue().size(), 1);
        QCOMPARE(controller.downloadQueue().constFirst().toMap().value("name").toString(),
                 QStringLiteral("Nexus mod 556"));
        controller.cancelDownload();
    }

    void coldNxmLinkRejectsInvalidLinksWithoutStartingDownload() {
        Fixture fixture;
        QVERIFY(fixture.create());
        NexusModsController controller(fixture.settingsPath, fixture.database, &fixture.secretStore);
        const qint64 future = QDateTime::currentSecsSinceEpoch() + 3600;
        const QStringList invalidUrls{
            QStringLiteral("nxm://skyrim/mods/555/files/777?key=abc&expires=%1").arg(future),
            QStringLiteral("nxm://reddeadredemption2/mods/555/files/777?key=abc&expires=1"),
            QStringLiteral("nxm://reddeadredemption2/mods/555/files/777?expires=%1").arg(future),
            QStringLiteral("nxm://reddeadredemption2/mods/555/files/abc?key=abc&expires=%1")
                .arg(future),
            QStringLiteral("https://www.nexusmods.com/reddeadredemption2/mods/555")};
        for (const QString& url : invalidUrls)
            QVERIFY(!controller.handleNxmUrl(url));
        QVERIFY(!controller.downloadActive());
        QVERIFY(controller.downloadQueue().isEmpty());
    }

    void archiveCleanupModePersistsAndValidates() {
        Fixture fixture;
        QVERIFY(fixture.create());
        {
            NexusModsController controller(fixture.settingsPath, fixture.database, &fixture.secretStore);
            QCOMPARE(controller.archiveCleanupMode(), QStringLiteral("confirm"));
            controller.setArchiveCleanupMode(QStringLiteral("bogus"));
            QCOMPARE(controller.archiveCleanupMode(), QStringLiteral("confirm"));
            controller.setArchiveCleanupMode(QStringLiteral("always"));
            QCOMPARE(controller.archiveCleanupMode(), QStringLiteral("always"));
        }
        NexusModsController restored(fixture.settingsPath, fixture.database, &fixture.secretStore);
        QCOMPARE(restored.archiveCleanupMode(), QStringLiteral("always"));
    }

    void markInstalledAndCleanupByIds() {
        Fixture fixture;
        QVERIFY(fixture.create());
        NexusModsController controller(fixture.settingsPath, fixture.database, &fixture.secretStore);

        const QVariantMap noCleanup = controller.cleanupLibraryArchives({});
        QCOMPARE(noCleanup.value("count").toInt(), 0);
        QCOMPARE(noCleanup.value("bytes").toLongLong(), 0);
        QCOMPARE(controller.downloadLibrary().size(), 2);

        QVERIFY(!controller.markLibraryArchiveInstalled(QStringLiteral("entry-2")));
        QVERIFY(!controller.markLibraryArchiveInstalled(QStringLiteral("missing")));
        QVERIFY(controller.markLibraryArchiveInstalled(QStringLiteral("entry-1")));
        QVERIFY(controller.downloadLibrary().constFirst().toMap().value("installed").toBool());

        // Unknown and failed entries are left alone.
        const QVariantMap ignored = controller.cleanupLibraryArchives(
            {QStringLiteral("entry-2"), QStringLiteral("missing")});
        QCOMPARE(ignored.value("count").toInt(), 0);
        QCOMPARE(controller.downloadLibrary().size(), 2);

        const qint64 archiveBytes = QFileInfo(fixture.libraryDir + "/SampleMod.zip").size();
        const QVariantMap result = controller.cleanupLibraryArchives({QStringLiteral("entry-1")});
        QCOMPARE(result.value("count").toInt(), 1);
        QCOMPARE(result.value("bytes").toLongLong(), archiveBytes);
        QVERIFY(!QFileInfo::exists(fixture.libraryDir + "/SampleMod.zip"));
        QCOMPARE(controller.downloadLibrary().size(), 1);
        QCOMPARE(controller.downloadLibrary().constFirst().toMap().value("id").toString(),
                 QStringLiteral("entry-2"));
    }

    void readerRejectsInvalidIdWithoutNetwork() {
        Fixture fixture;
        QVERIFY(fixture.create());
        NexusModsController controller(fixture.settingsPath, fixture.database, &fixture.secretStore);
        QVERIFY(!controller.loadReaderMod(QStringLiteral("abc")));
        QVERIFY(controller.readerModId().isEmpty());
        QVERIFY(!controller.readerLoading());
        QVERIFY(controller.readerError().isEmpty());
        QVERIFY(controller.readerDetail().isEmpty());
    }

    void readerSamplePopulatesAndCachesByModId() {
        Fixture fixture;
        QVERIFY(fixture.create());
        NexusModsController controller(fixture.settingsPath, fixture.database, &fixture.secretStore);
        controller.showVisualReviewReaderSample(QStringLiteral("12140"),
                                                QStringLiteral("Sample: Engine Fix"));
        QCOMPARE(controller.readerModId(), QStringLiteral("12140"));
        QVERIFY(!controller.readerLoading());
        QVERIFY(controller.readerError().isEmpty());
        const QVariantMap detail = controller.readerDetail();
        QCOMPARE(detail.value("name").toString(), QStringLiteral("Sample: Engine Fix"));
        QVERIFY(
            detail.value("descriptionHtml").toString().contains(QStringLiteral("font-size:24px")));
        QSignalSpy changed(&controller, &NexusModsController::readerChanged);
        QVERIFY(controller.loadReaderMod(QStringLiteral("12140")));
        QCOMPARE(controller.readerDetail().value("name").toString(),
                 QStringLiteral("Sample: Engine Fix"));
        QVERIFY(!controller.readerLoading());
        QCOMPARE(changed.count(), 1);
    }

    void reviewSaveLibraryEntryEmitsSaveReady() {
        Fixture fixture;
        QVERIFY(fixture.create());
        NexusModsController controller(fixture.settingsPath, fixture.database, &fixture.secretStore);
        controller.showVisualReviewDownloadsSample();
        QSignalSpy saveSpy(&controller, &NexusModsController::saveReady);
        QSignalSpy packageSpy(&controller, &NexusModsController::packageReady);
        controller.reviewLibraryDownload(QStringLiteral("sample-entry-save"));
        QCOMPARE(saveSpy.count(), 1);
        QCOMPARE(packageSpy.count(), 0);
        const QList<QVariant> args = saveSpy.takeFirst();
        QVERIFY(args.at(0).toString().endsWith(QStringLiteral("SampleSave.zip")));
        QCOMPARE(args.at(1).toMap().value("purpose").toString(), QStringLiteral("save"));
    }

    void oldSaveDownloadIsReclassifiedFromArchive() {
        Fixture fixture;
        QVERIFY(fixture.create());
        QVERIFY(QFile::remove(fixture.libraryDir + "/SampleMod.zip"));
        QVERIFY(writeStoredZip(fixture.libraryDir + "/SampleMod.zip",
                               {QStringLiteral("README.txt"), QStringLiteral("SRDR30000")}));
        {
            NexusModsController controller(fixture.settingsPath, fixture.database, &fixture.secretStore);
            QCOMPARE(controller.downloadLibrary().constFirst().toMap().value("purpose").toString(),
                     QStringLiteral("save"));
            QSignalSpy saveSpy(&controller, &NexusModsController::saveReady);
            QSignalSpy packageSpy(&controller, &NexusModsController::packageReady);
            controller.reviewLibraryDownload(QStringLiteral("entry-1"));
            QCOMPARE(saveSpy.count(), 1);
            QCOMPARE(packageSpy.count(), 0);
        }
        NexusModsController restored(fixture.settingsPath, fixture.database, &fixture.secretStore);
        QCOMPARE(restored.downloadLibrary().constFirst().toMap().value("purpose").toString(),
                 QStringLiteral("save"));
    }

    void saveGameMetadataTagDetection() {
        const QJsonObject saveMod{
            {"tags", QJsonArray{QJsonObject{{"id", "1041"}, {"name", "Cheating"}},
                                QJsonObject{{"id", "1040"}, {"name", "Saved games"}}}}};
        QVERIFY(NexusSaveMetadata::hasSaveGameTag(saveMod));
        const QJsonObject normalMod{
            {"tags", QJsonArray{QJsonObject{{"id", "1"}, {"name", "Gameplay"}}}}};
        QVERIFY(!NexusSaveMetadata::hasSaveGameTag(normalMod));
        QVERIFY(NexusSaveMetadata::hasSaveGameTag(QVariantMap{
            {"tags", QVariantList{QStringLiteral("Cheating"), QStringLiteral("Saved games")}}}));
        QVERIFY(!NexusSaveMetadata::hasSaveGameTag(
            QVariantMap{{"tags", QVariantList{QStringLiteral("Gameplay")}}}));
    }

    void updateCheckWithNoLinkedModsCompletes() {
        Fixture fixture;
        QVERIFY(fixture.create());
        NexusModsController controller(fixture.settingsPath, fixture.database, &fixture.secretStore);
        controller.checkForUpdates({QVariantMap{{"key", "ASI:local.asi"}, {"name", "Local Only"}}});
        QVERIFY(!controller.updatesChecking());
        QCOMPARE(controller.updatesTotalCount(), 0);
        QCOMPARE(controller.updatesCheckedCount(), 0);
        QVERIFY(controller.updateResults().isEmpty());
        QVERIFY(!controller.updatesCheckedAt().isEmpty());
        QVERIFY(controller.nexusUpdateForMod(QStringLiteral("ASI:local.asi")).isEmpty());
    }
};

QTEST_GUILESS_MAIN(NexusDownloadManagerTests)
#include "NexusDownloadManagerTests.moc"
