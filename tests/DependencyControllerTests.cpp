#include <QtTest>

#include "../src/app/dependencies/DependencyController.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

class DependencyControllerTests final : public QObject {
    Q_OBJECT

  private slots:
    void scanTracksSelectedGameAndPersistsByPath() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString settingsPath = QDir(root.path()).filePath("satchel.ini");
        const QString gamePath = QDir(root.path()).filePath("game");
        QVERIFY(QDir().mkpath(gamePath));
        QFile executable(QDir(gamePath).filePath("RDR2.exe"));
        QVERIFY(executable.open(QIODevice::WriteOnly));
        executable.close();

        DependencyController controller(settingsPath);
        QVERIFY(controller.scanResult().isEmpty());
        const QVariantMap result = controller.scan(gamePath);
        QVERIFY(!result.isEmpty());
        QCOMPARE(controller.gamePath(), gamePath);
        QCOMPARE(controller.scanResult(), result);
        QCOMPARE(controller.savedScan(gamePath), result);
        QVERIFY(controller.savedScan(QDir(root.path()).filePath("another-game")).isEmpty());
        QVERIFY(controller.error().isEmpty());
    }

    void cacheFailurePreservesFreshScanAndSwitchClearsState() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString gamePath = root.filePath("game");
        QVERIFY(QDir().mkpath(gamePath));
        QFile executable(gamePath + "/RDR2.exe");
        QVERIFY(executable.open(QIODevice::WriteOnly));
        executable.close();
        QFile dependency(gamePath + "/OptiScaler.ini");
        QVERIFY(dependency.open(QIODevice::WriteOnly));
        dependency.close();

        // An existing directory cannot be replaced with a settings file.
        DependencyController controller(root.path());
        const QVariantMap result = controller.scan(gamePath);
        QVERIFY(result.value("optiscaler").toBool());
        QCOMPARE(controller.scanResult(), result);
        QVERIFY(!controller.error().isEmpty());
        controller.setGamePath(root.filePath("another-game"));
        QVERIFY(controller.scanResult().isEmpty());
        QVERIFY(controller.error().isEmpty());
    }

    void invalidScanClearsVisibleResult() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        DependencyController controller(QDir(root.path()).filePath("satchel.ini"));
        QVERIFY(controller.scan(QDir(root.path()).filePath("missing")).isEmpty());
        QVERIFY(controller.scanResult().isEmpty());
        QVERIFY(!controller.error().isEmpty());
    }
};

QTEST_GUILESS_MAIN(DependencyControllerTests)
#include "DependencyControllerTests.moc"
