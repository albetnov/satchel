#include "ConflictController.h"

#include "../game/GameLocator.h"
#include "ConflictScanner.h"

#include <QFileInfo>
#include <QHash>
#include <QtConcurrent/QtConcurrentRun>

#include <exception>
#include <utility>

namespace {
QString sourceName(const conflicts::Source& source) {
    if (source.synthetic) {
        if (source.id == QLatin1String("legacy:stream"))
            return QStringLiteral("LML stream folder");
        if (source.id == QLatin1String("legacy:replace"))
            return QStringLiteral("LML replace folder");
    }

    QString fileName = QFileInfo(source.path).fileName();
    if (!fileName.isEmpty())
        return fileName;
    return source.id;
}
} // namespace

ConflictController::ConflictController(QObject* parent)
    : ConflictController(ConflictScanner::scan, parent) {}

ConflictController::ConflictController(ScanFunction scanFunction, QObject* parent)
    : QObject(parent), m_scanFunction(std::move(scanFunction)) {
    connect(&m_scanWatcher, &QFutureWatcher<ScanOutcome>::finished, this, [this]() {
        const ScanOutcome outcome = m_scanWatcher.result();
        setScanning(false);
        if (outcome.generation != m_generation || outcome.path != m_gamePath)
            return;

        setError(outcome.error);
        if (outcome.error.isEmpty())
            m_result = toVariantMap(outcome.scanResult);
        else
            m_result.clear();
        emit resultChanged();
    });
}

ConflictController::~ConflictController() { m_scanWatcher.waitForFinished(); }

QString ConflictController::gamePath() const { return m_gamePath; }

void ConflictController::setGamePath(const QString& path) {
    if (m_gamePath == path)
        return;
    m_gamePath = path;
    ++m_generation;
    m_result.clear();
    setError({});
    emit gamePathChanged();
    emit resultChanged();
}

QVariantMap ConflictController::result() const { return m_result; }
bool ConflictController::scanning() const { return m_scanning; }
bool ConflictController::hasResult() const { return !m_result.isEmpty(); }
QString ConflictController::error() const { return m_error; }

void ConflictController::scanAsync() {
    if (m_scanning)
        return;

    const QString path = m_gamePath;
    const quint64 generation = m_generation;
    m_result.clear();
    emit resultChanged();
    const QString validationError = GameLocator::validateGamePath(path);
    if (!validationError.isEmpty()) {
        setError(validationError);
        const QFileInfo pathInfo(path);
        if (!pathInfo.isDir() || pathInfo.isSymLink()) {
            conflicts::ScanResult invalidDirectory;
            invalidDirectory.warnings.append(
                {QStringLiteral("INVALID_DIRECTORY"),
                 QStringLiteral("Game directory is not a readable directory."), path, 0});
            m_result = toVariantMap(invalidDirectory);
            emit resultChanged();
        }
        return;
    }

    setError({});
    setScanning(true);
    const ScanFunction scanFunction = m_scanFunction;
    m_scanWatcher.setFuture(QtConcurrent::run([scanFunction, path, generation]() {
        ScanOutcome outcome;
        outcome.path = path;
        outcome.generation = generation;
        try {
            outcome.scanResult = scanFunction(path);
        } catch (const std::exception& exception) {
            outcome.error = QString::fromUtf8(exception.what());
        } catch (...) {
            outcome.error = QStringLiteral("Conflict scan failed.");
        }
        return outcome;
    }));
}

QVariantMap ConflictController::toVariantMap(const conflicts::ScanResult& scanResult) {
    QVariantList findings;
    QVariantList warnings;
    QHash<QString, QString> names;
    for (const conflicts::Source& source : scanResult.sources)
        names.insert(source.id, sourceName(source));

    for (const conflicts::Finding& finding : scanResult.findings) {
        QStringList sourceNames;
        sourceNames.reserve(finding.sourceModIds.size());
        for (const QString& id : finding.sourceModIds)
            sourceNames.append(names.value(id, id));
        findings.append(QVariantMap{
            {QStringLiteral("category"), finding.category},
            {QStringLiteral("description"), finding.description},
            {QStringLiteral("resourceId"), finding.resourceId},
            {QStringLiteral("sourceModIds"), sourceNames},
            {QStringLiteral("evidencePaths"), finding.evidencePaths},
            {QStringLiteral("expectedWinner"),
             names.value(finding.expectedWinner, finding.expectedWinner)},
        });
    }

    for (const conflicts::Warning& warning : scanResult.warnings) {
        warnings.append(QVariantMap{
            {QStringLiteral("category"), warning.category},
            {QStringLiteral("message"), warning.message},
            {QStringLiteral("path"), warning.path},
            {QStringLiteral("line"), warning.line},
        });
    }

    return {{QStringLiteral("findings"), findings},
            {QStringLiteral("warnings"), warnings},
            {QStringLiteral("sourceCount"), scanResult.sources.size()},
            {QStringLiteral("claimCount"), scanResult.claims.size()}};
}

void ConflictController::setError(const QString& error) {
    if (m_error == error)
        return;
    m_error = error;
    emit errorChanged();
}

void ConflictController::setScanning(bool scanning) {
    if (m_scanning == scanning)
        return;
    m_scanning = scanning;
    emit scanningChanged();
}
