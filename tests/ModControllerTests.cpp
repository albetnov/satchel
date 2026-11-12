#include <QtTest>

#include "../src/app/mods/ModController.h"

#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>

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

bool writeZip(const QString& path) {
    struct archive* writer = archive_write_new();
    archive_write_set_format_zip(writer);
    const QByteArray encodedPath = QFile::encodeName(path);
    if (archive_write_open_filename(writer, encodedPath.constData()) != ARCHIVE_OK) {
        archive_write_free(writer);
        return false;
    }
    const auto addEntry = [writer](const char* name, const QByteArray& data, bool directory) {
        struct archive_entry* entry = archive_entry_new();
        archive_entry_set_pathname(entry, name);
        archive_entry_set_filetype(entry, directory ? AE_IFDIR : AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        archive_entry_set_size(entry, data.size());
        const bool wrote = archive_write_header(writer, entry) == ARCHIVE_OK &&
                           (directory || archive_write_data(writer, data.constData(), data.size()) ==
                                             data.size());
        archive_entry_free(entry);
        return wrote;
    };
    const bool wrote = addEntry("BountyExpansion.asi", "plugin!", false) &&
                       addEntry("BountyExpansion/", {}, true) &&
                       addEntry("BountyExpansion/settings.ini", "[Bounty]\n", false) &&
                       addEntry("Readme.txt", "Bounty expansion", false);
    const bool closed = archive_write_close(writer) == ARCHIVE_OK;
    archive_write_free(writer);
    return wrote && closed;
}
} // namespace

class ModControllerTests final : public QObject {
    Q_OBJECT

  private slots:
    void multiplePackageConfigsRemainInferred() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        qputenv("XDG_DATA_HOME", root.path().toUtf8());
        const QString game = root.filePath("game");
        const QString package = root.filePath("package");
        QVERIFY(writeFile(game + "/RDR2.exe", "game"));
        QVERIFY(writeFile(package + "/mod.asi", "plugin"));
        QVERIFY(writeFile(package + "/first.ini", "first"));
        QVERIFY(writeFile(package + "/second.ini", "second"));
        ModController controller(root.filePath("settings.ini"));
        controller.setGamePath(game);
        QSignalSpy inspected(&controller, &ModController::packageInspected);
        controller.inspectPackageAsync(package);
        QVERIFY(inspected.wait(5000));
        QSignalSpy completed(&controller, &ModController::importFinished);
        controller.importPackage(package, "ASI", "mod");
        QVERIFY(completed.wait(5000));
        QVERIFY(completed.takeFirst().at(0).toBool());
        QCOMPARE(controller.mods().constFirst().toMap().value("iniSource").toString(),
                 QStringLiteral("inferred"));
    }

    void archiveInspectionAndInstallAreAsynchronous() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        qputenv("XDG_DATA_HOME", root.path().toUtf8());
        const QString game = root.filePath("game");
        QVERIFY(writeFile(game + "/RDR2.exe", "game"));
        const QString archive = root.filePath("sample.zip");
        QVERIFY(writeZip(archive));

        ModController controller(root.filePath("settings.ini"));
        controller.setGamePath(game);
        QSignalSpy inspected(&controller, &ModController::packageInspected);
        controller.inspectPackageAsync(archive);
        QVERIFY(controller.inspecting());
        QVERIFY(inspected.wait(5000));
        const QVariantMap preview = inspected.takeFirst().at(0).toMap();
        QVERIFY2(preview.value("error").toString().isEmpty(),
                 qPrintable(preview.value("error").toString()));
        QCOMPARE(preview.value("suggestedTarget").toString(), QStringLiteral("ASI"));

        QSignalSpy completed(&controller, &ModController::importFinished);
        controller.importPackage(archive, "ASI", "sample");
        QVERIFY(completed.wait(5000));
        const auto result = completed.takeFirst();
        QVERIFY2(result.at(0).toBool(), "The archive installation failed.");
        QVERIFY(result.at(2).toString().isEmpty());
        QCOMPARE(readFile(game + "/BountyExpansion.asi"), QByteArray("plugin!"));
        QCOMPARE(readFile(game + "/BountyExpansion/settings.ini"), QByteArray("[Bounty]\n"));
        QCOMPARE(readFile(game + "/Readme.txt"), QByteArray("Bounty expansion"));
    }

    void folderImportPreservesGroupingAndPersists() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        qputenv("XDG_DATA_HOME", root.path().toUtf8());
        const QString game = root.filePath("game");
        const QString package = root.filePath("Cool Mod");
        QVERIFY(writeFile(game + "/RDR2.exe", "game"));
        QVERIFY(writeFile(game + "/CoolMod.asi", "old plugin"));
        QVERIFY(writeFile(package + "/CoolMod.asi", "plugin"));
        QVERIFY(writeFile(package + "/config/settings.ini", "[Mod]\nEnabled=true\n"));

        const QString settings = root.filePath("settings.ini");
        ModController controller(settings);
        controller.setGamePath(game);
        QSignalSpy inspected(&controller, &ModController::packageInspected);
        controller.inspectPackageAsync(package);
        QVERIFY(inspected.wait(5000));
        QVariantMap preview = inspected.takeFirst().at(0).toMap();
        QVERIFY2(preview.value("error").toString().isEmpty(), qPrintable(preview.value("error").toString()));
        QCOMPARE(preview.value("suggestedTarget").toString(), QStringLiteral("ASI"));
        preview = controller.previewTarget("ASI", "Cool Mod");
        QVERIFY(preview.value("error").toString().isEmpty());
        QCOMPARE(preview.value("conflicts").toList().size(), 1);

        QSignalSpy completed(&controller, &ModController::importFinished);
        controller.importPackage(package, "ASI", "Cool Mod");
        QVERIFY(completed.wait(5000));
        const auto result = completed.takeFirst();
        QVERIFY2(result.at(0).toBool(), qPrintable(result.at(1).toString()));
        QVERIFY(!result.at(2).toString().isEmpty());
        QCOMPARE(readFile(result.at(2).toString() + "/CoolMod.asi"), QByteArray("old plugin"));
        QCOMPARE(readFile(game + "/CoolMod.asi"), QByteArray("plugin"));
        QCOMPARE(readFile(game + "/config/settings.ini"),
                 QByteArray("[Mod]\nEnabled=true\n"));
        QCOMPARE(controller.mods().size(), 1);
        const QVariantMap imported = controller.mods().constFirst().toMap();
        QCOMPARE(imported.value("name").toString(), QStringLiteral("Cool Mod"));
        QCOMPARE(imported.value("iniPath").toString(), QStringLiteral("config/settings.ini"));
        QVERIFY(imported.value("imported").toBool());
        QCOMPARE(imported.value("iniSource").toString(), QStringLiteral("package"));

        ModController restored(settings);
        restored.setGamePath(game);
        QCOMPARE(restored.mods().size(), 1);
        QCOMPARE(restored.mods().constFirst().toMap().value("iniPath").toString(),
                 QStringLiteral("config/settings.ini"));
        QVERIFY(restored.mods().constFirst().toMap().value("imported").toBool());
        QCOMPARE(restored.mods().constFirst().toMap().value("iniSource").toString(),
                 QStringLiteral("package"));
    }

    void lmlImportRegistersEnabledEntry() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        qputenv("XDG_DATA_HOME", root.path().toUtf8());
        const QString game = root.filePath("game");
        const QString package = root.filePath("Horse Mod");
        QVERIFY(writeFile(game + "/RDR2.exe", "game"));
        QVERIFY(writeFile(game + "/lml/mods.xml", "<Mods/>"));
        QVERIFY(writeFile(package + "/install.xml", "<Install/>"));
        QVERIFY(writeFile(package + "/stream/horse.ydr", "asset"));

        ModController controller(root.filePath("settings.ini"));
        controller.setGamePath(game);
        const QVariantMap preview = controller.inspectPackage(package, "", "Horse Mod");
        QCOMPARE(preview.value("suggestedTarget").toString(), QStringLiteral("LML"));
        QVERIFY(controller.inspectPackage(package, "LML", "Horse Mod").value("error").toString().isEmpty());
        QSignalSpy completed(&controller, &ModController::importFinished);
        controller.importPackage(package, "LML", "Horse Mod");
        QVERIFY(completed.wait(5000));
        const auto result = completed.takeFirst();
        QVERIFY2(result.at(0).toBool(), qPrintable(result.at(1).toString()));
        QCOMPARE(readFile(result.at(2).toString() + "/lml/mods.xml"), QByteArray("<Mods/>"));
        QCOMPARE(readFile(game + "/lml/Horse Mod/stream/horse.ydr"), QByteArray("asset"));
        QFile xml(game + "/lml/mods.xml");
        QVERIFY(xml.open(QIODevice::ReadOnly));
        QDomDocument document;
        QVERIFY(document.setContent(&xml));
        const QDomElement entry = document.elementsByTagName("Mod").at(0).toElement();
        QCOMPARE(entry.attribute("folder"), QStringLiteral("Horse Mod"));
        QCOMPARE(entry.firstChildElement("Enabled").text(), QStringLiteral("true"));
        QCOMPARE(controller.mods().size(), 1);
        QVERIFY(controller.mods().constFirst().toMap().value("canToggle").toBool());
    }
};

QTEST_GUILESS_MAIN(ModControllerTests)
#include "ModControllerTests.moc"
