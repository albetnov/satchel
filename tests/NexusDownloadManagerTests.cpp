#include "../src/app/nexus/NexusModsController.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

namespace {
bool writeFile(const QString& path, const QByteArray& contents) {
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

struct Fixture {
    QTemporaryDir root;
    QString libraryDir;
    QString settingsPath;

    bool create() {
        if (!root.isValid())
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
        QSettings settings(settingsPath, QSettings::IniFormat);
        settings.setValue("Nexus/apiKey", "test-key");
        settings.setValue("Downloads/library",
                          QString::fromUtf8(QJsonDocument::fromVariant(entries).toJson(
                              QJsonDocument::Compact)));
        settings.sync();
        return settings.status() == QSettings::NoError;
    }
};
} // namespace

class NexusDownloadManagerTests final : public QObject {
    Q_OBJECT

  private slots:
    void libraryLoadsAndReportsFiles() {
        Fixture fixture;
        QVERIFY(fixture.create());
        NexusModsController controller(fixture.settingsPath);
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
        NexusModsController controller(fixture.settingsPath);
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
            NexusModsController controller(fixture.settingsPath);
            QVERIFY(controller.deleteLibraryDownload(QStringLiteral("entry-1")));
            QVERIFY(!QFileInfo::exists(fixture.libraryDir + "/SampleMod.zip"));
        }
        NexusModsController restored(fixture.settingsPath);
        QCOMPARE(restored.downloadLibrary().size(), 1);
        QCOMPARE(restored.downloadLibrary().constFirst().toMap().value("id").toString(),
                 QStringLiteral("entry-2"));
    }

    void retryFailedEntryEnqueuesThenCancelRecordsFailure() {
        Fixture fixture;
        QVERIFY(fixture.create());
        NexusModsController controller(fixture.settingsPath);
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
                QVERIFY(entry.value("error").toString()
                            .contains(QStringLiteral("cancelled"), Qt::CaseInsensitive));
                QVERIFY(entry.value("id").toString() != QStringLiteral("entry-2"));
            }
        }
        QVERIFY(foundCancelled);
    }

    void nexusLinkInfoRejectsInvalidLinksWithoutNetwork() {
        Fixture fixture;
        QVERIFY(fixture.create());
        NexusModsController controller(fixture.settingsPath);
        controller.fetchNexusLinkInfo(QStringLiteral("https://example.com/reddeadredemption2/mods/12"));
        QVERIFY(!controller.nexusLinkError().isEmpty());
        QVERIFY(!controller.nexusLinkLoading());
        QVERIFY(controller.nexusLinkInfo().isEmpty());
        controller.fetchNexusLinkInfo(QStringLiteral("https://www.nexusmods.com/reddeadredemption2/mods/abc"));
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

    void updateCheckWithNoLinkedModsCompletes() {
        Fixture fixture;
        QVERIFY(fixture.create());
        NexusModsController controller(fixture.settingsPath);
        controller.checkForUpdates(
            {QVariantMap{{"key", "ASI:local.asi"}, {"name", "Local Only"}}});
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
