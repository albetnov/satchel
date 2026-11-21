#include <QtTest>

#include "../src/app/conflicts/ConflictController.h"

#include <QDir>
#include <QFile>
#include <QSemaphore>
#include <QTemporaryDir>

#include <atomic>

namespace {
QString makeGamePath(QTemporaryDir& root) {
    const QString path = root.filePath("game");
    if (!QDir().mkpath(path))
        return {};
    QFile executable(QDir(path).filePath("RDR2.exe"));
    if (!executable.open(QIODevice::WriteOnly))
        return {};
    executable.close();
    return path;
}

conflicts::ScanResult sampleResult() {
    conflicts::ScanResult result;
    result.sources.append({QStringLiteral("lml:example"), QStringLiteral("/mods/Example Mod"),
                           conflicts::Activation::Enabled, 0, false});
    result.claims.append(conflicts::ResourceClaim{});
    result.findings.append({QStringLiteral("RESOURCE_OVERWRITE"),
                            QStringLiteral("Two mods replace the same resource."),
                            QStringLiteral("models/example"),
                            {QStringLiteral("lml:example"), QStringLiteral("asi:sample.asi")},
                            {QStringLiteral("/mods/Example Mod/install.xml")},
                            QStringLiteral("lml:example")});
    result.warnings.append({QStringLiteral("MANIFEST_WARNING"),
                            QStringLiteral("A manifest entry was skipped."),
                            QStringLiteral("/mods/Example Mod/install.xml"), 12});
    return result;
}
} // namespace

class ConflictControllerTests final : public QObject {
    Q_OBJECT

  private slots:
    void convertsScanToQmlResult() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString gamePath = makeGamePath(root);
        QVERIFY(!gamePath.isEmpty());

        ConflictController controller([](const QString&) { return sampleResult(); });
        controller.setGamePath(gamePath);
        controller.scanAsync();
        QTRY_VERIFY(!controller.scanning());

        QVERIFY(controller.error().isEmpty());
        QVERIFY(controller.hasResult());
        const QVariantMap result = controller.result();
        QCOMPARE(result.value("sourceCount").toInt(), 1);
        QCOMPARE(result.value("claimCount").toInt(), 1);
        const QVariantList findings = result.value("findings").toList();
        QCOMPARE(findings.size(), 1);
        const QVariantMap finding = findings.first().toMap();
        QCOMPARE(finding.value("category").toString(), QStringLiteral("RESOURCE_OVERWRITE"));
        QCOMPARE(finding.value("sourceModIds").toStringList(),
                 QStringList({QStringLiteral("Example Mod"), QStringLiteral("asi:sample.asi")}));
        QCOMPARE(finding.value("expectedWinner").toString(), QStringLiteral("Example Mod"));
        QCOMPARE(finding.value("evidencePaths").toStringList(),
                 QStringList({QStringLiteral("/mods/Example Mod/install.xml")}));
        const QVariantList warnings = result.value("warnings").toList();
        QCOMPARE(warnings.size(), 1);
        const QVariantMap warning = warnings.first().toMap();
        QCOMPARE(warning.value("category").toString(), QStringLiteral("MANIFEST_WARNING"));
        QCOMPARE(warning.value("message").toString(),
                 QStringLiteral("A manifest entry was skipped."));
        QCOMPARE(warning.value("path").toString(), QStringLiteral("/mods/Example Mod/install.xml"));
        QCOMPARE(warning.value("line").toInt(), 12);
    }

    void invalidPathReportsErrorWithoutStartingScan() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        std::atomic_int scanCalls = 0;
        ConflictController controller([&scanCalls](const QString&) {
            ++scanCalls;
            return conflicts::ScanResult{};
        });
        controller.setGamePath(root.filePath("not-a-game"));
        controller.scanAsync();

        QVERIFY(!controller.scanning());
        QVERIFY(!controller.error().isEmpty());
        QVERIFY(controller.hasResult());
        const QVariantList warnings = controller.result().value("warnings").toList();
        QCOMPARE(warnings.size(), 1);
        QCOMPARE(warnings.first().toMap().value("category").toString(),
                 QStringLiteral("INVALID_DIRECTORY"));
        QCOMPARE(scanCalls.load(), 0);
    }

    void ignoresResultWhenPathChangesAwayAndBackAndAllowsOneScanAtATime() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString gamePath = makeGamePath(root);
        QVERIFY(!gamePath.isEmpty());

        QSemaphore started;
        QSemaphore release;
        std::atomic_int scanCalls = 0;
        ConflictController controller([&](const QString&) {
            ++scanCalls;
            started.release();
            release.acquire();
            return sampleResult();
        });
        controller.setGamePath(gamePath);
        controller.scanAsync();
        QVERIFY(started.tryAcquire(1, 5000));
        QVERIFY(controller.scanning());

        controller.scanAsync();
        QCOMPARE(scanCalls.load(), 1);
        controller.setGamePath(root.filePath("another-game"));
        controller.setGamePath(gamePath);
        release.release();
        QTRY_VERIFY(!controller.scanning());

        QVERIFY(!controller.hasResult());
        QVERIFY(controller.result().isEmpty());
        QCOMPARE(scanCalls.load(), 1);
    }
};

QTEST_GUILESS_MAIN(ConflictControllerTests)
#include "ConflictControllerTests.moc"
