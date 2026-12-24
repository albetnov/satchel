#include "../src/app/diagnostics/ExceptionReporterController.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

class ExceptionReporterControllerTests : public QObject {
    Q_OBJECT
  private slots:
    void collectsAsynchronouslyAndExportsRedactedJson();
    void rejectsInvalidDirectoryAndGameFolderExport();
    void discardsResultsAfterGamePathChange();
};

void ExceptionReporterControllerTests::collectsAsynchronouslyAndExportsRedactedJson() {
    QTemporaryDir game;
    QTemporaryDir output;
    QVERIFY(game.isValid());
    QVERIFY(output.isValid());
    QStringList receivedLogs;
    diagnostics::ExceptionReporterController controller(
        [&receivedLogs](const diagnostics::Context& context) {
            receivedLogs = context.lmlLogs;
            diagnostics::Session session;
            session.id = QStringLiteral("test-report");
            session.platform = QStringLiteral("test-platform");
            session.gamePath = context.gamePath;
            session.generatedAt = QDateTime::currentDateTimeUtc();
            return session;
        });
    controller.setGamePath(game.path());
#ifdef Q_OS_WIN
    const QString logUrl = QUrl::fromLocalFile(game.filePath(QStringLiteral("lml.log"))).toString();
    const QString expectedLogPath = game.filePath(QStringLiteral("lml.log"));
#else
    const QString logUrl = QStringLiteral("file:///tmp/lml.log");
    const QString expectedLogPath = QStringLiteral("/tmp/lml.log");
#endif
    controller.setLmlLogPaths({logUrl});
    controller.collectAsync();
    QTRY_VERIFY_WITH_TIMEOUT(controller.hasResult(), 5000);
    QVERIFY(!controller.collecting());
    QCOMPARE(receivedLogs, QStringList{expectedLogPath});
    QCOMPARE(controller.result().value(QStringLiteral("reportId")).toString(),
             QStringLiteral("test-report"));

    const QString exportPath = output.filePath(QStringLiteral("report.json"));
    QVERIFY(controller.exportJson(exportPath));
    QFile report(exportPath);
    QVERIFY(report.open(QIODevice::ReadOnly));
    const auto json = QJsonDocument::fromJson(report.readAll()).object();
    QCOMPARE(json.value(QStringLiteral("reportId")).toString(), QStringLiteral("test-report"));
    QCOMPARE(json.value(QStringLiteral("gameContext"))
                 .toObject()
                 .value(QStringLiteral("gameDirectory"))
                 .toString(),
             QStringLiteral("[redacted]"));
}

void ExceptionReporterControllerTests::rejectsInvalidDirectoryAndGameFolderExport() {
    QTemporaryDir game;
    QVERIFY(game.isValid());
    diagnostics::ExceptionReporterController controller([](const diagnostics::Context& context) {
        diagnostics::Session session;
        session.gamePath = context.gamePath;
        session.snapshot.warnings.append({QStringLiteral("INVALID_DIRECTORY"),
                                          QStringLiteral("Directory is invalid."), context.gamePath,
                                          0});
        return session;
    });
    controller.setGamePath(game.path());
    controller.collectAsync();
    QTRY_VERIFY_WITH_TIMEOUT(!controller.collecting(), 5000);
    QVERIFY(!controller.hasResult());
    QCOMPARE(controller.error(), QStringLiteral("Directory is invalid."));

    diagnostics::ExceptionReporterController ready([](const diagnostics::Context& context) {
        diagnostics::Session session;
        session.gamePath = context.gamePath;
        return session;
    });
    ready.setGamePath(game.path());
    ready.collectAsync();
    QTRY_VERIFY_WITH_TIMEOUT(ready.hasResult(), 5000);
    QVERIFY(!ready.exportJson(game.filePath(QStringLiteral("report.json"))));
    QVERIFY(!QFile::exists(game.filePath(QStringLiteral("report.json"))));
}

void ExceptionReporterControllerTests::discardsResultsAfterGamePathChange() {
    QTemporaryDir firstGame;
    QTemporaryDir secondGame;
    QVERIFY(firstGame.isValid());
    QVERIFY(secondGame.isValid());
    QSemaphore started;
    QSemaphore release;
    diagnostics::ExceptionReporterController controller(
        [&started, &release](const diagnostics::Context& context) {
            started.release();
            release.acquire();
            diagnostics::Session session;
            session.gamePath = context.gamePath;
            return session;
        });
    controller.setGamePath(firstGame.path());
    controller.setLmlLogPaths({QStringLiteral("lml.log")});
    controller.collectAsync();
    QVERIFY(started.tryAcquire(1, 5000));
    controller.setGamePath(secondGame.path());
    QVERIFY(controller.lmlLogPaths().isEmpty());
    release.release();
    QTRY_VERIFY_WITH_TIMEOUT(!controller.collecting(), 5000);
    QVERIFY(!controller.hasResult());
    QVERIFY(controller.error().isEmpty());
}

QTEST_GUILESS_MAIN(ExceptionReporterControllerTests)
#include "ExceptionReporterControllerTests.moc"
