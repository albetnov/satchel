#include <QtTest>

#include "../src/app/dependencies/DependencyController.h"

#include <QDir>
#include <QFile>
#include <QSettings>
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

    void recordedOptiScalerVersionIsIncludedInScanResult() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString settingsPath = QDir(root.path()).filePath("satchel.ini");
        const QString gamePath = QDir(root.path()).filePath("game");
        QVERIFY(QDir().mkpath(gamePath));
        QFile executable(QDir(gamePath).filePath("RDR2.exe"));
        QVERIFY(executable.open(QIODevice::WriteOnly));
        executable.close();

        DependencyController controller(settingsPath);
        const QVariantMap result = controller.scan(gamePath);
        QVERIFY(!result.contains("optiscalerVersion"));
        QVERIFY(!controller.scanResult().contains("optiscalerVersion"));

        QSettings settings(settingsPath, QSettings::IniFormat);
        settings.setValue(QStringLiteral("Dependencies/optiscalerVersion"),
                          QStringLiteral("1.2.3"));
        settings.sync();
        QVERIFY(settings.status() == QSettings::NoError);

        QCOMPARE(controller.scanResult().value("optiscalerVersion").toString(),
                 QStringLiteral("1.2.3"));
        const QVariantMap rescanned = controller.scan(gamePath);
        QCOMPARE(rescanned.value("optiscalerVersion").toString(), QStringLiteral("1.2.3"));
        QCOMPARE(controller.scanResult(), rescanned);
    }

    void detectsAndPersistsDinput8AsiLoader() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString settingsPath = QDir(root.path()).filePath("satchel.ini");
        const QString gamePath = QDir(root.path()).filePath("game");
        QVERIFY(QDir().mkpath(gamePath));
        QFile executable(QDir(gamePath).filePath("RDR2.exe"));
        QVERIFY(executable.open(QIODevice::WriteOnly));
        executable.close();
        QFile loader(QDir(gamePath).filePath("dinput8.dll"));
        QVERIFY(loader.open(QIODevice::WriteOnly));
        loader.close();
        QFile scriptHook(QDir(gamePath).filePath("ScriptHookRDR2.dll"));
        QVERIFY(scriptHook.open(QIODevice::WriteOnly));
        scriptHook.close();

        DependencyController controller(settingsPath);
        const QVariantMap result = controller.scan(gamePath);
        QVERIFY(result.value("scripthook").toBool());
        QVERIFY(result.value("dinput8Loader").toBool());
        QCOMPARE(result.value("dinput8LoaderEvidence").toStringList(),
                 QStringList{QStringLiteral("dinput8.dll")});
        QCOMPARE(controller.savedScan(gamePath).value("dinput8Loader"), QVariant(true));
        QVERIFY(controller.dinput8LoaderPresent());

        DependencyController reopened(settingsPath);
        reopened.setGamePath(gamePath);
        QVERIFY(reopened.scanResult().value("dinput8Loader").toBool());
        QCOMPARE(reopened.scanResult().value("dinput8LoaderEvidence").toStringList(),
                 QStringList{QStringLiteral("dinput8.dll")});
        QVERIFY(reopened.dinput8LoaderPresent());
    }

    void refreshesDinput8LoaderCaseInsensitively() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString gamePath = QDir(root.path()).filePath("game");
        QVERIFY(QDir().mkpath(gamePath));
        QFile executable(QDir(gamePath).filePath("RDR2.exe"));
        QVERIFY(executable.open(QIODevice::WriteOnly));
        executable.close();

        DependencyController controller(QDir(root.path()).filePath("satchel.ini"));
        QSignalSpy presentChanged(&controller, &DependencyController::dinput8LoaderPresentChanged);
        controller.setGamePath(gamePath);
        QVERIFY(!controller.dinput8LoaderPresent());
        QVERIFY(controller.scan(gamePath).value("dinput8Loader").toBool() == false);

        QFile loader(QDir(gamePath).filePath("DINPUT8.DLL"));
        QVERIFY(loader.open(QIODevice::WriteOnly));
        loader.close();
        controller.refreshDinput8Loader();
        QVERIFY(controller.dinput8LoaderPresent());
        QCOMPARE(presentChanged.count(), 1);

        const QVariantMap rescanned = controller.scan(gamePath);
        QVERIFY(rescanned.value("dinput8Loader").toBool());
        QCOMPARE(rescanned.value("dinput8LoaderEvidence").toStringList(),
                 QStringList{QStringLiteral("DINPUT8.DLL")});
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
