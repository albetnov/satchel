#include "Collectors.h"
#include "ScriptHookTraceParser.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QUuid>

namespace diagnostics {
namespace {
constexpr qint64 maxBytes = 8LL * 1024 * 1024;
constexpr qint64 maxLine = 16LL * 1024;
constexpr qsizetype maxArtifacts = 128;
constexpr qsizetype maxEvents = 2000;
QString id() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
void readArtifact(const QString& path, bool log, const QString& type, CollectionResult& result) {
    if (result.artifacts.size() >= maxArtifacts) {
        if (!result.warnings.contains("Artifact limit reached."))
            result.warnings.append("Artifact limit reached.");
        return;
    }
    const QFileInfo info(path);
    if (!info.isFile() || info.isSymLink()) {
        result.warnings.append(
            QStringLiteral("Artifact unavailable or symbolic link: %1").arg(path));
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.warnings.append(QStringLiteral("Cannot read artifact: %1").arg(path));
        return;
    }
    Artifact artifact{id(),        info.absoluteFilePath(),     type,
                      info.size(), info.lastModified().toUTC(), {}};
    if (!log) {
        const QByteArray header = file.read(32);
        if (header.size() >= 32 && header.left(4) == QByteArray("MDMP", 4) &&
            static_cast<unsigned char>(header.at(4)) == 0x93 &&
            static_cast<unsigned char>(header.at(5)) == 0xa7) {
            artifact.format = "windows_minidump";
        } else {
            artifact.format = "unknown";
            result.warnings.append(
                QStringLiteral("Unrecognized or truncated crash artifact: %1").arg(path));
        }
        result.artifacts.append(artifact);
        return;
    }
    artifact.format = "text";
    result.artifacts.append(artifact);
    qint64 consumed = 0;
    int line = 0;
    while (!file.atEnd() && consumed < maxBytes && result.events.size() < maxEvents) {
        QByteArray bytes = file.readLine(qMin(maxLine + 1, maxBytes - consumed + 1));
        if (bytes.isEmpty())
            break;
        consumed += bytes.size();
        ++line;
        if (!bytes.endsWith('\n') && !file.atEnd()) {
            result.warnings.append(QStringLiteral("Log line or byte limit reached: %1").arg(path));
            break;
        }
        result.events.append({id(),
                              "unknown",
                              "unknown",
                              type,
                              QString::fromUtf8(bytes).trimmed(),
                              artifact.id,
                              line,
                              {},
                              {}});
    }
    if (!file.atEnd())
        result.warnings.append(QStringLiteral("Log collection truncated: %1").arg(path));
    if (file.error() != QFileDevice::NoError)
        result.warnings.append(QStringLiteral("Error reading artifact: %1").arg(path));
}
void readScriptHookArtifact(const QString& path, CollectionResult& result) {
    if (result.artifacts.size() >= maxArtifacts) {
        result.warnings.append("Artifact limit reached.");
        return;
    }
    const QFileInfo info(path);
    if (!info.isFile() || info.isSymLink()) {
        result.warnings.append(
            QStringLiteral("ScriptHook log unavailable or a symbolic link: %1").arg(path));
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.warnings.append(QStringLiteral("Cannot read ScriptHook log: %1").arg(path));
        return;
    }
    const qint64 start = qMax<qint64>(0, info.size() - maxBytes);
    if (start > 0) {
        if (!file.seek(start)) {
            result.warnings.append(QStringLiteral("Cannot seek in ScriptHook log: %1").arg(path));
            return;
        }
        file.readLine(); // discard a possibly partial first line
        result.warnings.append(
            QStringLiteral("ScriptHook log limited to its most recent 8 MiB: %1").arg(path));
    }
    Artifact artifact{id(),        info.absoluteFilePath(),     QStringLiteral("scripthook"),
                      info.size(), info.lastModified().toUTC(), QStringLiteral("text")};
    result.artifacts.append(artifact);
    QStringList lines;
    int line = 0;
    while (!file.atEnd()) {
        QByteArray bytes = file.readLine(maxLine + 1);
        if (bytes.isEmpty())
            break;
        ++line;
        if (bytes.size() > maxLine && !bytes.endsWith('\n')) {
            while (!file.atEnd()) {
                const QByteArray remainder = file.readLine(maxLine + 1);
                if (remainder.isEmpty() || remainder.endsWith('\n'))
                    break;
            }
            bytes = bytes.left(maxLine);
            result.warnings.append(
                QStringLiteral("Long ScriptHook log line truncated: %1").arg(path));
        }
        lines.append(QString::fromUtf8(bytes).trimmed());
        if (lines.size() > maxEvents)
            lines.removeFirst();
    }
    const int firstLine = static_cast<int>(qMax<qsizetype>(1, line - lines.size() + 1));
    for (qsizetype index = 0; index < lines.size(); ++index) {
        result.events.append({id(),
                              QStringLiteral("unknown"),
                              QStringLiteral("unknown"),
                              QStringLiteral("scripthook"),
                              lines.at(index),
                              artifact.id,
                              firstLine + static_cast<int>(index),
                              {},
                              {}});
    }
    const auto incidents = parseScriptHookIncidents(lines);
    for (ScriptHookIncident incident : incidents) {
        incident.artifactId = artifact.id;
        // Parser line numbers refer to the bounded line window, as do these events.
        incident.firstLine += firstLine - 1;
        incident.lastLine += firstLine - 1;
        result.scriptHookIncidents.append(incident);
        for (Event& event : result.events) {
            if (event.artifactId != artifact.id || event.line < incident.firstLine ||
                event.line > incident.lastLine)
                continue;
            event.category = QStringLiteral("script_exception");
            event.severity = QStringLiteral("error");
            event.moduleName = incident.moduleName;
        }
    }
    if (!lines.isEmpty())
        result.traceExcerpts.append(recentScriptHookTrace(lines, info.fileName()));
}
void collectPaths(const QStringList& paths, const QString& type, bool log,
                  CollectionResult& result) {
    for (const auto& path : paths)
        readArtifact(path, log, type, result);
}
} // namespace
CollectionResult LmlLogCollector::collect(const Context& context) const {
    CollectionResult result;
    collectPaths(context.lmlLogs, "lml", true, result);
    return result;
}
CollectionResult WindowsDiagnosticCollector::collect(const Context& context) const {
    CollectionResult result;
    collectPaths(context.crashFiles, "windows", false, result);
    return result;
}
CollectionResult ProtonDiagnosticCollector::collect(const Context& context) const {
    CollectionResult result;
    collectPaths(context.protonCrashFiles, "proton_crash", false, result);
    QStringList logs = context.protonLogs;
    const QString directory =
        context.protonLogDir.isEmpty() ? QDir::homePath() : context.protonLogDir;
    const QString defaultLog = QDir(directory).filePath("steam-1174180.log");
    if (QFileInfo::exists(defaultLog) && !logs.contains(defaultLog))
        logs.append(defaultLog);
    if (logs.isEmpty())
        result.warnings.append("Proton log unavailable; logging may not be enabled.");
    collectPaths(logs, "proton", true, result);
    if (!context.protonCrashDir.isEmpty()) {
        const QFileInfo dirInfo(context.protonCrashDir);
        if (!dirInfo.isDir() || dirInfo.isSymLink()) {
            result.warnings.append("Proton crash directory is unavailable or a symbolic link.");
        } else {
            QDirIterator entries(context.protonCrashDir, QDir::Files | QDir::NoSymLinks);
            while (entries.hasNext()) {
                if (result.artifacts.size() >= maxArtifacts) {
                    result.warnings.append("Artifact limit reached.");
                    break;
                }
                readArtifact(entries.next(), false, "proton_crash", result);
            }
        }
    }
    return result;
}

CollectionResult ScriptHookDiagnosticCollector::collect(const Context& context) const {
    CollectionResult result;
    QStringList paths;
    const QString defaultLog =
        QDir(context.gamePath).filePath(QStringLiteral("ScriptHookRDR2.log"));
    if (QFileInfo::exists(defaultLog) && !paths.contains(defaultLog))
        paths.append(defaultLog);
    for (const QString& path : paths)
        readScriptHookArtifact(path, result);
    return result;
}
} // namespace diagnostics
