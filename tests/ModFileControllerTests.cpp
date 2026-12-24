#include "../src/app/mods/ModFileController.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

#include <filesystem>

namespace {
bool writeFile(const QString& path, const QByteArray& contents) {
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}
} // namespace

class ModFileControllerTests final : public QObject {
    Q_OBJECT
  private slots:
    void readsAndSavesNestedFiles() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QVERIFY(writeFile(root.filePath("lml/mod/config/settings.ini"), "[Mod]\nEnabled=true\n"));
        QVERIFY(writeFile(root.filePath("lml/mod/logs/mod.log"), "started\n"));
        ModFileController controller;
        controller.loadIni(root.path(), "lml/mod/config/settings.ini");
        QTRY_VERIFY(!controller.iniLoading());
        QVERIFY2(controller.iniError().isEmpty(), qPrintable(controller.iniError()));
        QCOMPARE(controller.iniText(), QStringLiteral("[Mod]\nEnabled=true\n"));
        controller.setIniText("[Mod]\nEnabled=false\n");
        QVERIFY(controller.saveIni());
        QFile file(root.filePath("lml/mod/config/settings.ini"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("[Mod]\nEnabled=false\n"));
        controller.loadLog(root.path(), "lml/mod/logs/mod.log");
        QTRY_VERIFY(!controller.logLoading());
        QVERIFY2(controller.logError().isEmpty(), qPrintable(controller.logError()));
        QCOMPARE(controller.logText(), QStringLiteral("started\n"));
    }

    void rejectsTraversalAndLinkedDirectories() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QVERIFY(writeFile(root.filePath("outside/settings.ini"), "outside"));
        QVERIFY(QDir().mkpath(root.filePath("game")));
        ModFileController controller;
        controller.loadIni(root.filePath("game"), "../outside/settings.ini");
        QTRY_VERIFY(!controller.iniLoading());
        QVERIFY(!controller.iniError().isEmpty());
        std::error_code error;
        std::filesystem::create_directory_symlink(
            QDir::toNativeSeparators(root.filePath("outside")).toStdString(),
            QDir::toNativeSeparators(root.filePath("game/link")).toStdString(), error);
        if (error)
            QSKIP("Directory symlinks are unavailable");
        controller.loadIni(root.filePath("game"), "link/settings.ini");
        QTRY_VERIFY(!controller.iniLoading());
        QVERIFY(!controller.iniError().isEmpty());
    }
};

QTEST_GUILESS_MAIN(ModFileControllerTests)
#include "ModFileControllerTests.moc"
