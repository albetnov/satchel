#include "../src/app/saves/SaveManagerController.h"

#include "../src/app/dependencies/ArchiveExtractor.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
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

QByteArray readFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

bool writeZip(const QString& path, const QList<QPair<QString, QByteArray>>& entries) {
    struct archive* writer = archive_write_new();
    archive_write_set_format_zip(writer);
    const QByteArray encodedPath = QFile::encodeName(path);
    if (archive_write_open_filename(writer, encodedPath.constData()) != ARCHIVE_OK) {
        archive_write_free(writer);
        return false;
    }
    bool wrote = true;
    for (const auto& [name, data] : entries) {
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

QString findBackup(const QString& profilePath, const QByteArray& contents) {
    const QDir backups(QDir(profilePath).filePath(QStringLiteral("Satchel Backups")));
    const QFileInfoList dirs =
        backups.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo& dir : dirs) {
        if (readFile(QDir(dir.absoluteFilePath()).filePath("SRDR30000")) == contents)
            return dir.absoluteFilePath();
    }
    return {};
}
} // namespace

class SaveManagerTests final : public QObject {
    Q_OBJECT

  private slots:
    void stagesDirectSaveAndInstallsWithBackup() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString game = root.filePath("game");
        const QString profile = root.filePath("profile");
        QVERIFY(QDir().mkpath(game));
        QVERIFY(QDir().mkpath(profile));
        QVERIFY(writeFile(profile + "/SRDR30000", "old-save"));
        const QString source = root.filePath("SRDR30001");
        QVERIFY(writeFile(source, "new-save"));

        SaveManagerController controller(root.filePath("settings.ini"));
        QVERIFY(controller.useProfile(profile));
        QVERIFY(controller.stageImport(source, {}));
        QVERIFY(controller.pendingImportActive());
        QCOMPARE(controller.pendingSourceName(), QStringLiteral("SRDR30001"));
        QCOMPARE(controller.pendingSourceOrigin(), QStringLiteral("Local file"));
        QVERIFY(controller.pendingError().isEmpty());
        const QVariantList candidates = controller.pendingCandidates();
        QCOMPARE(candidates.size(), 1);
        QCOMPARE(candidates.constFirst().toMap().value("name").toString(),
                 QStringLiteral("SRDR30001"));
        const QString stagedPath = candidates.constFirst().toMap().value("path").toString();
        QVERIFY(stagedPath != source);
        QCOMPARE(readFile(stagedPath), QByteArray("new-save"));

        QVERIFY(controller.installSave(stagedPath, QStringLiteral("SRDR30000")));
        QCOMPARE(readFile(profile + "/SRDR30000"), QByteArray("new-save"));
        QVERIFY(!findBackup(profile, "old-save").isEmpty());
        controller.clearPendingImport();
        QVERIFY(!controller.pendingImportActive());
        QVERIFY(controller.pendingCandidates().isEmpty());
    }

    void stagesArchiveCandidatesAndIgnoresDocs() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString archive = root.filePath("save-pack.zip");
        QVERIFY(writeZip(archive,
                         {{QStringLiteral("README.txt"), "instructions"},
                          {QStringLiteral("SRDR30002"), "save-a"},
                          {QStringLiteral("nested/SRDR30003"), "save-b"}}));

        SaveManagerController controller(root.filePath("settings.ini"));
        const QVariantMap metadata{{"fileName", "save-pack.zip"},
                                   {"modId", "195"},
                                   {"sourceUrl", "https://www.nexusmods.com/reddeadredemption2/mods/195"}};
        QVERIFY(controller.stageImport(archive, metadata));
        QVERIFY(controller.pendingImportActive());
        QCOMPARE(controller.pendingSourceName(), QStringLiteral("save-pack.zip"));
        QCOMPARE(controller.pendingSourceOrigin(), QStringLiteral("Nexus download"));
        QCOMPARE(controller.pendingCandidates().size(), 2);
        QStringList names;
        for (const QVariant& value : controller.pendingCandidates())
            names.append(value.toMap().value("name").toString());
        QVERIFY(names.contains(QStringLiteral("SRDR30002")));
        QVERIFY(names.contains(QStringLiteral("nested/SRDR30003")));
        QVERIFY(!names.contains(QStringLiteral("README.txt")));
    }

    void archiveDetectsSaveEntryWithoutExtraction() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString saveArchive = root.filePath("with-save.zip");
        QVERIFY(writeZip(saveArchive,
                         {{QStringLiteral("README.txt"), "instructions"},
                          {QStringLiteral("nested/SRDR30003"), "save"}}));
        QString error;
        QVERIFY(ArchiveExtractor::containsFileWithPrefix(saveArchive, QStringLiteral("SRDR3"),
                                                         error));
        QVERIFY(error.isEmpty());
        const QString docsArchive = root.filePath("docs.zip");
        QVERIFY(writeZip(docsArchive, {{QStringLiteral("README.txt"), "instructions"}}));
        error.clear();
        QVERIFY(!ArchiveExtractor::containsFileWithPrefix(docsArchive, QStringLiteral("SRDR3"),
                                                          error));
        QVERIFY(error.isEmpty());
    }

    void archiveWithoutSaveReportsExplicitError() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString archive = root.filePath("docs.zip");
        QVERIFY(writeZip(archive, {{QStringLiteral("README.txt"), "instructions"}}));

        SaveManagerController controller(root.filePath("settings.ini"));
        QVERIFY(!controller.stageImport(archive, {}));
        QVERIFY(controller.pendingImportActive());
        QVERIFY(controller.pendingCandidates().isEmpty());
        QVERIFY(controller.pendingError().contains(QStringLiteral("No RDR 2 Story Mode save")));
    }

    void missingSourceReportsError() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        SaveManagerController controller(root.filePath("settings.ini"));
        QVERIFY(!controller.stageImport(root.filePath("missing.zip"), {}));
        QVERIFY(!controller.pendingError().isEmpty());
    }
};

QTEST_GUILESS_MAIN(SaveManagerTests)
#include "SaveManagerTests.moc"
