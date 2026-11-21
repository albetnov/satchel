#include "ConflictController.h"

#include "../game/GameLocator.h"
#include "ConflictScanner.h"

#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QtConcurrent/QtConcurrentRun>

#include <exception>
#include <utility>

namespace {
bool isPresentationWarningCategory(const QString& category) {
    return category == QLatin1String("MISSING_RESOURCE") ||
           category == QLatin1String("UNRESOLVED_RESOURCE") ||
           category == QLatin1String("UNSUPPORTED_MAPPING");
}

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

void appendUnique(QStringList& values, const QStringList& additions) {
    for (const QString& value : additions) {
        if (!value.isEmpty() && !values.contains(value))
            values.append(value);
    }
}

QString normalizedCategory(const QString& category) { return category.toUpper(); }

QString warningKey(const QString& category, const QString& message, const QString& path, int line) {
    return normalizedCategory(category) + QLatin1Char('\x1f') + message + QLatin1Char('\x1f') +
           path + QLatin1Char('\x1f') + QString::number(line);
}

qsizetype appendWarning(QVariantList& warnings, const QString& category, const QString& message,
                        const QString& path, int line, const QStringList& sources,
                        const QStringList& evidencePaths,
                        QHash<QString, qsizetype>& warningIndices) {
    const QString key = warningKey(category, message, path, line);
    const auto existing = warningIndices.constFind(key);
    if (existing != warningIndices.cend()) {
        QVariantMap warning = warnings.at(existing.value()).toMap();
        QStringList mergedSources = warning.value(QStringLiteral("sources")).toStringList();
        appendUnique(mergedSources, sources);
        QStringList mergedEvidence = warning.value(QStringLiteral("evidencePaths")).toStringList();
        appendUnique(mergedEvidence, evidencePaths);
        warning.insert(QStringLiteral("sources"), mergedSources);
        warning.insert(QStringLiteral("evidencePaths"), mergedEvidence);
        warnings[existing.value()] = warning;
        return existing.value();
    }

    warningIndices.insert(key, warnings.size());
    const qsizetype index = warnings.size();
    warnings.append(QVariantMap{
        {QStringLiteral("category"), category},
        {QStringLiteral("message"), message},
        {QStringLiteral("path"), path},
        {QStringLiteral("line"), line},
        {QStringLiteral("sources"), sources},
        {QStringLiteral("evidencePaths"), evidencePaths},
    });
    return index;
}

void enrichWarning(QVariantList& warnings, qsizetype index, const conflicts::Warning& sourceWarning,
                   QHash<QString, qsizetype>& warningIndices) {
    QVariantMap warning = warnings.at(index).toMap();
    QStringList evidencePaths = warning.value(QStringLiteral("evidencePaths")).toStringList();
    appendUnique(evidencePaths,
                 sourceWarning.path.isEmpty() ? QStringList{} : QStringList{sourceWarning.path});
    warning.insert(QStringLiteral("evidencePaths"), evidencePaths);
    // The finding supplies the affected resource path; the parser warning supplies the
    // source message and manifest line that the Finding type does not carry.
    warning.insert(QStringLiteral("message"), sourceWarning.message);
    warning.insert(QStringLiteral("line"), sourceWarning.line);
    warnings[index] = warning;
    warningIndices.insert(
        warningKey(warning.value(QStringLiteral("category")).toString(), sourceWarning.message,
                   warning.value(QStringLiteral("path")).toString(), sourceWarning.line),
        index);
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
    QHash<QString, qsizetype> warningIndices;
    QHash<QString, QList<qsizetype>> diagnosticEvidenceIndices;
    QHash<QString, QString> names;
    for (const conflicts::Source& source : scanResult.sources)
        names.insert(source.id, sourceName(source));

    for (const conflicts::Finding& finding : scanResult.findings) {
        QStringList sourceNames;
        sourceNames.reserve(finding.sourceModIds.size());
        for (const QString& id : finding.sourceModIds)
            sourceNames.append(names.value(id, id));
        if (isPresentationWarningCategory(finding.category)) {
            const QString path =
                finding.evidencePaths.isEmpty() ? QString{} : finding.evidencePaths.constLast();
            const qsizetype warningIndex =
                appendWarning(warnings, finding.category, finding.description, path, 0, sourceNames,
                              finding.evidencePaths, warningIndices);
            const QString normalized = normalizedCategory(finding.category);
            for (const QString& evidencePath : finding.evidencePaths) {
                const QString evidenceKey = normalized + QLatin1Char('\x1f') + evidencePath;
                diagnosticEvidenceIndices[evidenceKey].append(warningIndex);
            }
            continue;
        }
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
        const QString normalized = normalizedCategory(warning.category);
        const QString evidenceKey = normalized + QLatin1Char('\x1f') + warning.path;
        const QList<qsizetype> indexedCandidates = diagnosticEvidenceIndices.value(evidenceKey);
        QSet<qsizetype> candidates;
        for (qsizetype index : indexedCandidates)
            candidates.insert(index);
        if (!warning.path.isEmpty() && candidates.size() == 1) {
            enrichWarning(warnings, *candidates.cbegin(), warning, warningIndices);
            continue;
        }
        appendWarning(warnings, warning.category, warning.message, warning.path, warning.line, {},
                      warning.path.isEmpty() ? QStringList{} : QStringList{warning.path},
                      warningIndices);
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
