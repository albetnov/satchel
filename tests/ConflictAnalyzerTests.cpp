#include "../src/app/conflicts/ConflictAnalyzer.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace conflicts;

namespace {
QString writeFile(const QString& path, const QByteArray& contents) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return {};
    if (file.write(contents) != contents.size())
        return {};
    return path;
}

ResourceClaim claim(const QString& source, const QString& path) {
    ResourceClaim result;
    result.sourceModId = source;
    result.physicalPath = path;
    result.canonicalId = QStringLiteral("rdr2:/textures/example.ytd");
    result.resolution = Resolution::Resolved;
    result.activation = Activation::Enabled;
    return result;
}
} // namespace

class ConflictAnalyzerTests final : public QObject {
    Q_OBJECT
  private slots:
    void classifiesReplacementContents() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString first =
            writeFile(directory.filePath(QStringLiteral("first.bin")), "identical");
        const QString second =
            writeFile(directory.filePath(QStringLiteral("second.bin")), "identical");
        const QString third =
            writeFile(directory.filePath(QStringLiteral("third.bin")), "different");
        QVERIFY(!first.isEmpty());
        QVERIFY(!second.isEmpty());
        QVERIFY(!third.isEmpty());

        ScanResult result;
        result.claims = {claim(QStringLiteral("one"), first), claim(QStringLiteral("one"), second)};
        ConflictAnalyzer::analyze(result);
        QVERIFY(result.findings.isEmpty());

        result.claims = {claim(QStringLiteral("one"), first), claim(QStringLiteral("two"), second)};
        ConflictAnalyzer::analyze(result);

        QCOMPARE(result.findings.size(), 1);
        QCOMPARE(result.findings.first().category, QStringLiteral("IDENTICAL_DUPLICATE"));
        QVERIFY(result.findings.first().expectedWinner.isEmpty());

        result.claims.append(claim(QStringLiteral("three"), third));
        ConflictAnalyzer::analyze(result);
        QCOMPARE(result.findings.size(), 1);
        QCOMPARE(result.findings.first().category, QStringLiteral("RESOURCE_OVERWRITE"));
        QCOMPARE(result.findings.first().sourceModIds.size(), 3);
    }

    void reportsNonReplacementClaimStates() {
        ScanResult result;
        ResourceClaim missing;
        missing.sourceModId = QStringLiteral("missing-mod");
        missing.resolution = Resolution::Missing;
        missing.originalGamePath = QStringLiteral("data/example.ymt");
        ResourceClaim unresolved;
        unresolved.sourceModId = QStringLiteral("unknown-mod");
        unresolved.resolution = Resolution::Unresolved;
        ResourceClaim unsupported;
        unsupported.sourceModId = QStringLiteral("unsupported-mod");
        unsupported.resolution = Resolution::Unsupported;
        result.claims = {missing, unresolved, unsupported};

        ConflictAnalyzer::analyze(result);

        QCOMPARE(result.findings.size(), 3);
        QCOMPARE(result.findings.at(0).category, QStringLiteral("MISSING_RESOURCE"));
        QCOMPARE(result.findings.at(1).category, QStringLiteral("UNRESOLVED_RESOURCE"));
        QCOMPARE(result.findings.at(2).category, QStringLiteral("UNSUPPORTED_MAPPING"));
    }

    void ignoresDisabledClaimsAndKeepsDataFilesPotential() {
        ScanResult result;
        ResourceClaim disabled = claim(QStringLiteral("disabled-one"), QStringLiteral("unused-a"));
        disabled.activation = Activation::Disabled;
        ResourceClaim anotherDisabled =
            claim(QStringLiteral("disabled-two"), QStringLiteral("unused-b"));
        anotherDisabled.activation = Activation::Disabled;
        ResourceClaim dataOne = claim(QStringLiteral("data-one"), QStringLiteral("unused-c"));
        dataOne.kind = ResourceKind::DataFile;
        ResourceClaim dataTwo = claim(QStringLiteral("data-two"), QStringLiteral("unused-d"));
        dataTwo.kind = ResourceKind::DataFile;
        result.claims = {disabled, anotherDisabled, dataOne, dataTwo};

        ConflictAnalyzer::analyze(result);

        QCOMPARE(result.findings.size(), 1);
        QCOMPARE(result.findings.first().category, QStringLiteral("POTENTIAL_DATA_CONFLICT"));
        QVERIFY(result.findings.first().expectedWinner.isEmpty());
    }

    void reportsHashErrorsWithoutGuessingConflict() {
        ScanResult result;
        result.claims = {claim(QStringLiteral("one"), QStringLiteral("missing-one")),
                         claim(QStringLiteral("two"), QStringLiteral("missing-two"))};

        ConflictAnalyzer::analyze(result);

        QVERIFY(result.findings.isEmpty());
        QCOMPARE(result.warnings.size(), 2);
        QCOMPARE(result.warnings.first().category, QStringLiteral("HASH_ERROR"));
    }
};

QTEST_MAIN(ConflictAnalyzerTests)
#include "ConflictAnalyzerTests.moc"
