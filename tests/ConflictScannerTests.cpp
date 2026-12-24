#include "../src/app/conflicts/ConflictScanner.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QTemporaryDir>
#include <QtTest>

namespace {
void put(const QString& root, const QString& path, const QByteArray& contents) {
    const QString target = QDir(root).filePath(path);
    QDir().mkpath(QFileInfo(target).path());
    QFile file(target);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(contents), contents.size());
}

bool hasWarning(const conflicts::ScanResult& result, const QString& category) {
    for (const auto& warning : result.warnings) {
        if (warning.category == category)
            return true;
    }
    return false;
}
} // namespace

class ConflictScannerTests final : public QObject {
    Q_OBJECT
  private slots:
    void discoveryAndMalformedManifest() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        put(dir.path(), "lml/mods.xml",
            "<Mods><Mod folder=\"one\"><Enabled>true</Enabled></Mod><Mod "
            "folder=\"absent\"><Enabled>true</Enabled></Mod></Mods>");
        put(dir.path(), "lml/one/install.xml", "<broken>");
        put(dir.path(), "lml/stream/unknown.ytd", "x");
        put(dir.path(), "test.asi", "x");
        const auto result = ConflictScanner::scan(dir.path());
        QVERIFY(result.sources.size() >= 4);
        QVERIFY(!result.warnings.isEmpty());
        bool missing = false;
        for (const auto& source : result.sources)
            missing |= source.activation == conflicts::Activation::Missing;
        QVERIFY(missing);
    }

    void explicitMappingsAndActivation() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        put(dir.path(), "lml/mods.xml",
            "<Mods>"
            "<Mod folder=\"alpha\"><Enabled>true</Enabled></Mod>"
            "<Mod folder=\"beta\"><Enabled>true</Enabled></Mod>"
            "<Mod folder=\"disabled\"><Enabled>false</Enabled></Mod>"
            "</Mods>");
        put(dir.path(), "lml/alpha/install.xml",
            "<EasyInstall><Files>"
            "<FileReplacement><FilePath>replace/shared.ytd</FilePath>"
            "<GamePath>update:/x64/textures/shared.ytd</GamePath></FileReplacement>"
            "<FileReplacement><FilePath>replace/alpha.ydr</FilePath>"
            "<GamePath>x64/models/alpha.ydr</GamePath></FileReplacement>"
            "</Files></EasyInstall>");
        put(dir.path(), "lml/alpha/replace/shared.ytd", "alpha");
        put(dir.path(), "lml/alpha/replace/alpha.ydr", "alpha model");
        put(dir.path(), "lml/beta/install.xml",
            "<EasyInstall><Files><FileReplacement>"
            "<FilePath>replace/shared.ytd</FilePath>"
            "<GamePath>UPDATE/x64/textures/shared.ytd</GamePath>"
            "</FileReplacement></Files></EasyInstall>");
        put(dir.path(), "lml/beta/replace/shared.ytd", "beta");
        put(dir.path(), "lml/disabled/install.xml",
            "<EasyInstall><Files><FileReplacement>"
            "<FilePath>replace/shared.ytd</FilePath>"
            "<GamePath>update:/x64/textures/shared.ytd</GamePath>"
            "</FileReplacement></Files></EasyInstall>");
        put(dir.path(), "lml/disabled/replace/shared.ytd", "disabled");

        const auto result = ConflictScanner::scan(dir.path());
        QCOMPARE(result.claims.size(), 4);

        QSet<QString> alphaTargets;
        bool disabledClaim = false;
        for (const auto& claim : result.claims) {
            if (claim.sourceModId == "lml:alpha")
                alphaTargets.insert(claim.canonicalId);
            if (claim.sourceModId == "lml:disabled") {
                disabledClaim = true;
                QCOMPARE(claim.activation, conflicts::Activation::Disabled);
            }
        }
        QCOMPARE(alphaTargets.size(), 2);
        QVERIFY(alphaTargets.contains("game:update:/x64/textures/shared.ytd"));
        QVERIFY(alphaTargets.contains("game:x64/models/alpha.ydr"));
        QVERIFY(disabledClaim);

        QCOMPARE(result.findings.size(), 1);
        const auto& finding = result.findings.constFirst();
        QCOMPARE(finding.category, QStringLiteral("RESOURCE_OVERWRITE"));
        QCOMPARE(finding.resourceId, QStringLiteral("game:update:/x64/textures/shared.ytd"));
        QCOMPARE(finding.sourceModIds.size(), 2);
        QVERIFY(finding.sourceModIds.contains("lml:alpha"));
        QVERIFY(finding.sourceModIds.contains("lml:beta"));
        QVERIFY(!finding.sourceModIds.contains("lml:disabled"));
    }

    void traversalAndAmbiguousMappingsAreNotGuessed() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        put(dir.path(), "lml/mods.xml",
            "<Mods><Mod folder=\"unsafe\"><Enabled>true</Enabled></Mod></Mods>");
        put(dir.path(), "lml/unsafe/install.xml",
            "<EasyInstall><Files>"
            "<FileReplacement><FilePath>../../outside.ytd</FilePath>"
            "<GamePath>update:/x64/outside.ytd</GamePath></FileReplacement>"
            "<FileReplacement><FilePath>replace/bad-target.ytd</FilePath>"
            "<GamePath>../../update:/x64/bad-target.ytd</GamePath></FileReplacement>"
            "<FileReplacements><FilePath>replace/folder</FilePath>"
            "<GamePath>update:/x64/ambiguous/</GamePath></FileReplacements>"
            "</Files></EasyInstall>");
        put(dir.path(), "lml/unsafe/replace/bad-target.ytd", "bad target");
        put(dir.path(), "lml/unsafe/replace/folder/model.ytd", "folder member");

        const auto result = ConflictScanner::scan(dir.path());
        QVERIFY(hasWarning(result, QStringLiteral("unsafe_manifest_path")));
        QVERIFY(hasWarning(result, QStringLiteral("unsupported_mapping")));
        QCOMPARE(result.claims.size(), 1);
        const auto& unresolved = result.claims.constFirst();
        QCOMPARE(unresolved.resolution, conflicts::Resolution::Unresolved);
        QVERIFY(unresolved.canonicalId.isEmpty());
        QVERIFY(unresolved.originalGamePath.isEmpty());
    }

    void sourcePathCaseMismatchResolvesToUniqueEntry() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        put(dir.path(), "lml/mods.xml",
            "<Mods><Mod folder=\"case\"><Enabled>true</Enabled></Mod></Mods>");
        put(dir.path(), "lml/case/install.xml",
            "<EasyInstall><Resource><FileReplacement>"
            "<FilePath>x64/Mp009/content.xml</FilePath>"
            "<GamePath>dlc_mp009:/content.xml</GamePath>"
            "</FileReplacement></Resource></EasyInstall>");
        put(dir.path(), "lml/case/x64/mp009/content.xml", "content");

        const auto result = ConflictScanner::scan(dir.path());
        QCOMPARE(result.claims.size(), 1);
        QCOMPARE(result.claims.constFirst().resolution, conflicts::Resolution::Resolved);
        QCOMPARE(QDir::fromNativeSeparators(result.claims.constFirst().physicalPath),
                 QDir::fromNativeSeparators(
                     QFileInfo(QDir(dir.path()).filePath("lml/case/x64/mp009/content.xml"))
                         .canonicalFilePath()));
        QVERIFY(!hasWarning(result, QStringLiteral("missing_resource")));
        QVERIFY(!hasWarning(result, QStringLiteral("ambiguous_source_path")));
    }

    void missingSourcePathWarningIncludesAllComponents() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        put(dir.path(), "lml/mods.xml",
            "<Mods><Mod folder=\"missing\"><Enabled>true</Enabled></Mod></Mods>");
        put(dir.path(), "lml/missing/install.xml",
            "<EasyInstall><Resource><FileReplacement>"
            "<FilePath>replace/not-installed/deep/asset.ytd</FilePath>"
            "<GamePath>update:/x64/asset.ytd</GamePath>"
            "</FileReplacement></Resource></EasyInstall>");
        put(dir.path(), "lml/missing/replace/present.txt", "present");

        const auto result = ConflictScanner::scan(dir.path());
        QCOMPARE(result.claims.size(), 1);
        QCOMPARE(result.claims.constFirst().resolution, conflicts::Resolution::Missing);
        bool fullPathReported = false;
        for (const auto& warning : result.warnings) {
            if (warning.category == QLatin1String("missing_resource") &&
                QDir::fromNativeSeparators(warning.path)
                    .endsWith(QStringLiteral("/replace/not-installed/deep/asset.ytd")))
                fullPathReported = true;
        }
        QVERIFY(fullPathReported);
    }

    void ambiguousCaseInsensitiveSourcePathIsReported() {
#ifdef Q_OS_WIN
        QSKIP("Case-distinct sibling names cannot coexist on typical Windows filesystems.");
#else
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        put(dir.path(), "lml/mods.xml",
            "<Mods><Mod folder=\"case\"><Enabled>true</Enabled></Mod></Mods>");
        put(dir.path(), "lml/case/install.xml",
            "<EasyInstall><Resource><FileReplacement>"
            "<FilePath>x64/MP009/content.xml</FilePath>"
            "<GamePath>dlc_mp009:/content.xml</GamePath>"
            "</FileReplacement></Resource></EasyInstall>");
        put(dir.path(), "lml/case/x64/mp009/content.xml", "lower");
        put(dir.path(), "lml/case/x64/Mp009/content.xml", "upper");

        const auto result = ConflictScanner::scan(dir.path());
        QVERIFY(result.claims.isEmpty());
        QVERIFY(hasWarning(result, QStringLiteral("ambiguous_source_path")));
        QVERIFY(!hasWarning(result, QStringLiteral("missing_resource")));
#endif
    }

    void ambiguousCaseInsensitiveFolderPathIsReported() {
#ifdef Q_OS_WIN
        QSKIP("Case-distinct sibling names cannot coexist on typical Windows filesystems.");
#else
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        put(dir.path(), "lml/mods.xml",
            "<Mods><Mod folder=\"case\"><Enabled>true</Enabled></Mod></Mods>");
        put(dir.path(), "lml/case/install.xml",
            "<EasyInstall><Resource><FileReplacements>"
            "<FilePath>replace/ITEMS</FilePath>"
            "<GamePath>update:/items/</GamePath>"
            "</FileReplacements></Resource></EasyInstall>");
        put(dir.path(), "lml/case/replace/items/one.ytd", "lower");
        put(dir.path(), "lml/case/replace/Items/two.ytd", "upper");

        const auto result = ConflictScanner::scan(dir.path());
        QVERIFY(result.claims.isEmpty());
        QVERIFY(hasWarning(result, QStringLiteral("ambiguous_source_path")));
        QVERIFY(!hasWarning(result, QStringLiteral("unsafe_manifest_path")));
        QVERIFY(!hasWarning(result, QStringLiteral("missing_resource")));
#endif
    }
};

QTEST_MAIN(ConflictScannerTests)
#include "ConflictScannerTests.moc"
