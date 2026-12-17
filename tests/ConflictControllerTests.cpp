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
        const QVariantList sources = finding.value("sources").toList();
        QCOMPARE(sources.size(), 2);
        const QVariantMap knownSource = sources.at(0).toMap();
        QCOMPARE(knownSource.value("id").toString(), QStringLiteral("lml:example"));
        QCOMPARE(knownSource.value("name").toString(), QStringLiteral("Example Mod"));
        QCOMPARE(knownSource.value("activation").toString(), QStringLiteral("enabled"));
        QCOMPARE(knownSource.value("kind").toString(), QStringLiteral("LML"));
        QCOMPARE(knownSource.value("path").toString(), QStringLiteral("/mods/Example Mod"));
        QCOMPARE(knownSource.value("synthetic").toBool(), false);
        const QVariantMap unknownSource = sources.at(1).toMap();
        QCOMPARE(unknownSource.value("id").toString(), QStringLiteral("asi:sample.asi"));
        QCOMPARE(unknownSource.value("activation").toString(), QStringLiteral("unknown"));
        QCOMPARE(unknownSource.value("kind").toString(), QStringLiteral("ASI"));
        QCOMPARE(unknownSource.value("synthetic").toBool(), false);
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

    void presentsResourceDiagnosticsAsWarningsAndMergesDuplicates() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString gamePath = makeGamePath(root);
        QVERIFY(!gamePath.isEmpty());

        ConflictController controller([](const QString&) {
            conflicts::ScanResult result = sampleResult();
            result.findings.append(
                {QStringLiteral("MISSING_RESOURCE"),
                 QStringLiteral("The manifest references a source file that is missing."),
                 QStringLiteral("missing-a"),
                 {QStringLiteral("lml:example")},
                 {QStringLiteral("/mods/Example Mod/install.xml"),
                  QStringLiteral("/mods/Example Mod/missing.dat")},
                 {}});
            result.findings.append(
                {QStringLiteral("MISSING_RESOURCE"),
                 QStringLiteral("The manifest references a source file that is missing."),
                 QStringLiteral("missing-b"),
                 {QStringLiteral("lml:example")},
                 {QStringLiteral("/mods/Example Mod/install.xml"),
                  QStringLiteral("/mods/Example Mod/another-missing.dat")},
                 {}});
            result.findings.append(
                {QStringLiteral("UNRESOLVED_RESOURCE"),
                 QStringLiteral("The effective game resource could not be determined confidently."),
                 QStringLiteral("unresolved"),
                 {QStringLiteral("lml:example")},
                 {QStringLiteral("/mods/Example Mod/install.xml"),
                  QStringLiteral("/mods/Example Mod/unresolved.dat")},
                 {}});
            result.findings.append(
                {QStringLiteral("UNSUPPORTED_MAPPING"),
                 QStringLiteral("The manifest mapping is relevant but not supported."),
                 QStringLiteral("unsupported"),
                 {QStringLiteral("lml:example")},
                 {QStringLiteral("/mods/Example Mod/install.xml"),
                  QStringLiteral("/mods/Example Mod/unsupported.dat")},
                 {}});
            result.warnings.append(
                {QStringLiteral("missing_resource"),
                 QStringLiteral("A manifest references a source file that does not exist."),
                 QStringLiteral("/mods/Example Mod/missing.dat"), 8});
            result.warnings.append(
                {QStringLiteral("missing_resource"),
                 QStringLiteral("A manifest references a source file that does not exist."),
                 QStringLiteral("/mods/Example Mod/install.xml"), 20});
            result.warnings.append(
                {QStringLiteral("missing_resource"),
                 QStringLiteral("The manifest references a source file that is missing."),
                 QStringLiteral("/mods/Other Mod/missing.dat"), 0});
            return result;
        });
        controller.setGamePath(gamePath);
        controller.scanAsync();
        QTRY_VERIFY(!controller.scanning());

        const QVariantMap result = controller.result();
        const QVariantList findings = result.value("findings").toList();
        QCOMPARE(findings.size(), 1);
        QCOMPARE(findings.first().toMap().value("category").toString(),
                 QStringLiteral("RESOURCE_OVERWRITE"));

        const QVariantList warnings = result.value("warnings").toList();
        QCOMPARE(warnings.size(), 7);
        const auto warningAtPath = [&warnings](const QString& path, int line = -1) {
            for (const QVariant& entry : warnings) {
                const QVariantMap warning = entry.toMap();
                if (warning.value("path").toString() == path &&
                    (line < 0 || warning.value("line").toInt() == line))
                    return warning;
            }
            return QVariantMap{};
        };
        const QVariantMap missing = warningAtPath(QStringLiteral("/mods/Example Mod/missing.dat"));
        QCOMPARE(missing.value("category").toString(), QStringLiteral("MISSING_RESOURCE"));
        QCOMPARE(missing.value("message").toString(),
                 QStringLiteral("A manifest references a source file that does not exist."));
        QCOMPARE(missing.value("path").toString(), QStringLiteral("/mods/Example Mod/missing.dat"));
        QCOMPARE(missing.value("line").toInt(), 8);
        QCOMPARE(missing.value("sources").toStringList(),
                 QStringList{QStringLiteral("Example Mod")});
        QCOMPARE(missing.value("evidencePaths").toStringList(),
                 QStringList({QStringLiteral("/mods/Example Mod/install.xml"),
                              QStringLiteral("/mods/Example Mod/missing.dat")}));
        QCOMPARE(warningAtPath(QStringLiteral("/mods/Example Mod/another-missing.dat"))
                     .value("category")
                     .toString(),
                 QStringLiteral("MISSING_RESOURCE"));
        QCOMPARE(warningAtPath(QStringLiteral("/mods/Example Mod/unresolved.dat"))
                     .value("category")
                     .toString(),
                 QStringLiteral("UNRESOLVED_RESOURCE"));
        QCOMPARE(warningAtPath(QStringLiteral("/mods/Example Mod/unsupported.dat"))
                     .value("category")
                     .toString(),
                 QStringLiteral("UNSUPPORTED_MAPPING"));
        const QVariantMap manifestWarning =
            warningAtPath(QStringLiteral("/mods/Example Mod/install.xml"), 20);
        QCOMPARE(manifestWarning.value("line").toInt(), 20);
        QCOMPARE(
            warningAtPath(QStringLiteral("/mods/Other Mod/missing.dat")).value("path").toString(),
            QStringLiteral("/mods/Other Mod/missing.dat"));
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
