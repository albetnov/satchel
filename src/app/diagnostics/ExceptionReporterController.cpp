#include "ExceptionReporterController.h"

#include "DiagnosticReportJson.h"
#include "ExceptionReporter.h"

#include "../game/GameLocator.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUrl>
#include <QtConcurrent/QtConcurrentRun>

#include <exception>
#include <utility>

namespace diagnostics {

ExceptionReporterController::ExceptionReporterController(QObject* parent)
    : ExceptionReporterController(ExceptionReporter::collect, parent) {}

ExceptionReporterController::ExceptionReporterController(CollectFunction collectFunction,
                                                         QObject* parent)
    : QObject(parent), m_collectFunction(std::move(collectFunction)) {
    connect(&m_watcher, &QFutureWatcher<Outcome>::finished, this, [this]() {
        const Outcome outcome = m_watcher.result();
        setCollecting(false);
        if (outcome.generation != m_generation || outcome.gamePath != m_gamePath)
            return;
        setError(outcome.error);
        if (!outcome.error.isEmpty()) {
            setStatus(QStringLiteral("Collection failed"));
            return;
        }
        m_reportJson = diagnostics::reportJson(outcome.session);
        const QJsonDocument document = QJsonDocument::fromJson(m_reportJson);
        m_result = document.object().toVariantMap();
        QVariantList artifactRows = m_result.value(QStringLiteral("artifacts")).toList();
        for (qsizetype index = 0;
             index < artifactRows.size() && index < outcome.session.artifacts.size(); ++index) {
            QVariantMap artifact = artifactRows.at(index).toMap();
            artifact.insert(QStringLiteral("path"), outcome.session.artifacts.at(index).path);
            artifactRows[index] = artifact;
        }
        m_result.insert(QStringLiteral("artifacts"), artifactRows);
        QVariantList conflictRows = m_result.value(QStringLiteral("conflictFindings")).toList();
        qsizetype snapshotFindingIndex = 0;
        for (qsizetype index = 0; index < conflictRows.size(); ++index) {
            QVariantMap finding = conflictRows.at(index).toMap();
            if (snapshotFindingIndex < outcome.session.snapshot.findings.size()) {
                finding.insert(
                    QStringLiteral("evidencePaths"),
                    outcome.session.snapshot.findings.at(snapshotFindingIndex).evidencePaths);
                ++snapshotFindingIndex;
            }
            conflictRows[index] = finding;
        }
        m_result.insert(QStringLiteral("conflictFindings"), conflictRows);
        QVariantList warningRows = m_result.value(QStringLiteral("warnings")).toList();
        for (qsizetype index = 0;
             index < warningRows.size() && index < outcome.session.snapshot.warnings.size();
             ++index) {
            QVariantMap warning = warningRows.at(index).toMap();
            warning.insert(QStringLiteral("detail"),
                           outcome.session.snapshot.warnings.at(index).message);
            warningRows[index] = warning;
        }
        m_result.insert(QStringLiteral("warnings"), warningRows);
        emit resultChanged();
        setStatus(QStringLiteral("Report ready"));
    });
}

ExceptionReporterController::~ExceptionReporterController() { m_watcher.waitForFinished(); }

QString ExceptionReporterController::gamePath() const { return m_gamePath; }
void ExceptionReporterController::setGamePath(const QString& path) {
    const QString normalized = localPath(path);
    if (m_gamePath == normalized)
        return;
    m_gamePath = normalized;
    ++m_generation;
    m_result.clear();
    m_reportJson.clear();
    m_lmlLogPaths.clear();
    m_protonLogPaths.clear();
    m_protonCrashFilePaths.clear();
    m_crashFilePaths.clear();
    m_protonLogDir.clear();
    m_protonCrashDir.clear();
    setError({});
    setStatus({});
    emit gamePathChanged();
    emit inputsChanged();
    emit resultChanged();
}

QStringList ExceptionReporterController::lmlLogPaths() const { return m_lmlLogPaths; }
void ExceptionReporterController::setLmlLogPaths(const QStringList& paths) {
    m_lmlLogPaths.clear();
    for (const auto& path : paths)
        m_lmlLogPaths.append(localPath(path));
    emit inputsChanged();
}
QStringList ExceptionReporterController::protonLogPaths() const { return m_protonLogPaths; }
void ExceptionReporterController::setProtonLogPaths(const QStringList& paths) {
    m_protonLogPaths.clear();
    for (const auto& path : paths)
        m_protonLogPaths.append(localPath(path));
    emit inputsChanged();
}
QStringList ExceptionReporterController::protonCrashFilePaths() const {
    return m_protonCrashFilePaths;
}
void ExceptionReporterController::setProtonCrashFilePaths(const QStringList& paths) {
    m_protonCrashFilePaths.clear();
    for (const auto& path : paths)
        m_protonCrashFilePaths.append(localPath(path));
    emit inputsChanged();
}
QStringList ExceptionReporterController::crashFilePaths() const { return m_crashFilePaths; }
void ExceptionReporterController::setCrashFilePaths(const QStringList& paths) {
    m_crashFilePaths.clear();
    for (const auto& path : paths)
        m_crashFilePaths.append(localPath(path));
    emit inputsChanged();
}
QString ExceptionReporterController::protonLogDir() const { return m_protonLogDir; }
void ExceptionReporterController::setProtonLogDir(const QString& path) {
    m_protonLogDir = localPath(path);
    emit inputsChanged();
}
QString ExceptionReporterController::protonCrashDir() const { return m_protonCrashDir; }
void ExceptionReporterController::setProtonCrashDir(const QString& path) {
    m_protonCrashDir = localPath(path);
    emit inputsChanged();
}
bool ExceptionReporterController::collecting() const { return m_collecting; }
QString ExceptionReporterController::status() const { return m_status; }
QString ExceptionReporterController::error() const { return m_error; }
QVariantMap ExceptionReporterController::result() const { return m_result; }
bool ExceptionReporterController::hasResult() const { return !m_result.isEmpty(); }

void ExceptionReporterController::collectAsync() {
    if (m_collecting)
        return;
    diagnostics::Context context;
    context.gamePath = m_gamePath;
    context.lmlLogs = m_lmlLogPaths;
    context.protonLogs = m_protonLogPaths;
    context.protonCrashFiles = m_protonCrashFilePaths;
    context.crashFiles = m_crashFilePaths;
    context.protonLogDir = m_protonLogDir;
    context.protonCrashDir = m_protonCrashDir;
    const quint64 generation = m_generation;
    const QString gamePath = m_gamePath;
    m_result.clear();
    m_reportJson.clear();
    emit resultChanged();
    setError({});
    setStatus(QStringLiteral("Collecting diagnostics…"));
    setCollecting(true);
    const CollectFunction collectFunction = m_collectFunction;
    m_watcher.setFuture(QtConcurrent::run([context, generation, gamePath, collectFunction]() {
        Outcome outcome;
        outcome.generation = generation;
        outcome.gamePath = gamePath;
        try {
            outcome.session = collectFunction(context);
            for (const auto& warning : outcome.session.snapshot.warnings) {
                if (warning.category == QLatin1String("INVALID_DIRECTORY")) {
                    outcome.error = warning.message;
                    break;
                }
            }
        } catch (const std::exception& exception) {
            outcome.error = QString::fromUtf8(exception.what());
        } catch (...) {
            outcome.error = QStringLiteral("Diagnostic collection failed.");
        }
        return outcome;
    }));
}

bool ExceptionReporterController::exportJson(const QString& selectedPath) {
    QString path = localPath(selectedPath);
    QString failure;
    if (m_result.isEmpty()) {
        failure = QStringLiteral("Collect a report before exporting.");
    } else if (path.isEmpty()) {
        failure = QStringLiteral("Choose a file path for the report.");
    } else {
        const QString gameRoot = QDir::fromNativeSeparators(QFileInfo(m_gamePath).canonicalFilePath());
        const QFileInfo target(path);
        const QString canonicalTarget = QDir::fromNativeSeparators(target.canonicalFilePath());
        const QString canonicalParent =
            QDir::fromNativeSeparators(QFileInfo(target.absolutePath()).canonicalFilePath());
        const QString targetPath =
            canonicalTarget.isEmpty()
                ? (canonicalParent.isEmpty()
                       ? QDir::fromNativeSeparators(QDir::cleanPath(target.absoluteFilePath()))
                       : QDir::fromNativeSeparators(
                             QDir(canonicalParent).filePath(target.fileName())))
                : canonicalTarget;
        const QString rootPrefix = gameRoot.isEmpty()
                                       ? QString{}
                                       : (gameRoot.endsWith('/') ? gameRoot : gameRoot + '/');
        if (!gameRoot.isEmpty() && (targetPath == gameRoot || targetPath.startsWith(rootPrefix))) {
            failure = QStringLiteral("Choose a report location outside the game folder.");
        } else if (!QDir().mkpath(target.absolutePath())) {
            failure = QStringLiteral("Could not create the report folder.");
        } else {
            QSaveFile file(path);
            if (!file.open(QIODevice::WriteOnly)) {
                failure = QStringLiteral("Could not write the report: %1").arg(file.errorString());
            } else if (file.write(m_reportJson) != m_reportJson.size()) {
                failure = QStringLiteral("Could not write the complete report: %1")
                              .arg(file.errorString());
            } else if (!file.commit()) {
                failure = QStringLiteral("Could not save the report: %1").arg(file.errorString());
            } else {
                setError({});
                setStatus(QStringLiteral("Report saved"));
            }
        }
    }
    if (!failure.isEmpty()) {
        setError(failure);
        setStatus(QStringLiteral("Export failed"));
    }
    emit exportFinished(failure.isEmpty(), path, failure);
    return failure.isEmpty();
}

QString ExceptionReporterController::localPath(const QString& path) {
    const QUrl url(path);
    return url.isLocalFile() ? url.toLocalFile() : path;
}

void ExceptionReporterController::setCollecting(bool value) {
    if (m_collecting == value)
        return;
    m_collecting = value;
    emit collectingChanged();
}
void ExceptionReporterController::setStatus(const QString& value) {
    if (m_status == value)
        return;
    m_status = value;
    emit statusChanged();
}
void ExceptionReporterController::setError(const QString& value) {
    if (m_error == value)
        return;
    m_error = value;
    emit errorChanged();
}

} // namespace diagnostics
