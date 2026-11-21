#include "../src/app/diagnostics/Collectors.h"
#include "../src/app/diagnostics/DiagnosticCorrelator.h"
#include "../src/app/diagnostics/DiagnosticReportJson.h"
#include "../src/app/diagnostics/ExceptionReporter.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

class ExceptionReporterTests : public QObject {
    Q_OBJECT
  private slots:
    void artifactsAndPrivacy();
    void snapshotsAndCorrelation();
};
void ExceptionReporterTests::artifactsAndPrivacy() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QFile log(dir.filePath("lml.log"));
    QVERIFY(log.open(QIODevice::WriteOnly));
    log.write("ordinary process exit /home/private/user\nunknown line\n");
    log.close();
    QFile dump(dir.filePath("dump.bin"));
    QVERIFY(dump.open(QIODevice::WriteOnly));
    QByteArray header(32, '\0');
    header.replace(0, 4, "MDMP");
    header[4] = static_cast<char>(0x93);
    header[5] = static_cast<char>(0xa7);
    dump.write(header);
    dump.close();
    diagnostics::Context context;
    context.gamePath = dir.path();
    context.lmlLogs = {log.fileName()};
    context.crashFiles = {dump.fileName(), dir.filePath("missing")};
    const auto session = diagnostics::ExceptionReporter::collect(context);
    QCOMPARE(session.artifacts.size(), 2);
    QCOMPARE(session.events.size(), 2);
    QCOMPARE(session.events.first().category, "unknown");
    QCOMPARE(session.artifacts.last().format, "windows_minidump");
    QVERIFY(!session.warnings.isEmpty());
    const QByteArray json = diagnostics::reportJson(session);
    QVERIFY(!json.contains(dir.path().toUtf8()));
    QVERIFY(!json.contains("/home/private/user"));
    const auto document = QJsonDocument::fromJson(json);
    QCOMPARE(document.object().value("schemaVersion").toInt(), 1);
}
void ExceptionReporterTests::snapshotsAndCorrelation() {
    QTemporaryDir dir;
    diagnostics::Context context;
    context.gamePath = dir.path();
    auto first = diagnostics::ExceptionReporter::collect(context);
    QFile asi(dir.filePath("example.asi"));
    QVERIFY(asi.open(QIODevice::WriteOnly));
    asi.close();
    auto second = diagnostics::ExceptionReporter::collect(context);
    QCOMPARE(first.snapshot.sources.size(), 0);
    QCOMPARE(second.snapshot.sources.size(), 1);
    diagnostics::Event event;
    event.id = "event1";
    event.moduleName = "example.asi";
    second.events.append(event);
    diagnostics::correlate(second);
    QCOMPARE(second.findings.size(), 1);
    QCOMPARE(second.findings.first().strength, "possible_association");
    QCOMPARE(second.findings.first().evidenceIds.first(), "event1");
}
QTEST_GUILESS_MAIN(ExceptionReporterTests)
#include "ExceptionReporterTests.moc"
