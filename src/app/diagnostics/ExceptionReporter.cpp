#include "ExceptionReporter.h"
#include "../conflicts/ConflictScanner.h"
#include "Collectors.h"
#include "DiagnosticCorrelator.h"
#include <QFileInfo>
#include <QSysInfo>
#include <QUuid>

namespace diagnostics {
Session ExceptionReporter::collect(const Context& context) {
    Session session;
    session.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    session.platform = QSysInfo::productType();
    session.gamePath = context.gamePath;
    session.generatedAt = QDateTime::currentDateTimeUtc();
    session.snapshot = ConflictScanner::scan(context.gamePath);
    LmlLogCollector lml;
    WindowsDiagnosticCollector windows;
    ProtonDiagnosticCollector proton;
    ScriptHookDiagnosticCollector scriptHook;
    QList<const DiagnosticCollector*> collectors{&lml, &windows, &scriptHook};
#ifdef Q_OS_LINUX
    constexpr bool runningOnLinux = true;
#else
    constexpr bool runningOnLinux = false;
#endif
    if (runningOnLinux || !context.protonLogs.isEmpty() || !context.protonLogDir.isEmpty() ||
        !context.protonCrashDir.isEmpty())
        collectors.append(&proton);
    for (const auto* collector : collectors) {
        const auto result = collector->collect(context);
        session.artifacts.append(result.artifacts);
        session.events.append(result.events);
        session.traceExcerpts.append(result.traceExcerpts);
        for (const auto& incident : result.scriptHookIncidents) {
            Finding finding;
            finding.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            finding.category = QStringLiteral("SCRIPT_HOOK_MOD_ERROR");
            finding.severity = QStringLiteral("error");
            finding.strength = QStringLiteral("direct_log_evidence");
            finding.title =
                incident.moduleName.isEmpty()
                    ? QStringLiteral("ScriptHook logged a mod error")
                    : QStringLiteral("ScriptHook reported an error in %1").arg(incident.moduleName);
            finding.description =
                QStringLiteral("ScriptHook recorded %1. This confirms a mod error was logged; by "
                               "itself it does "
                               "not establish that the error caused the game to freeze or exit.")
                    .arg(incident.exceptionType);
            finding.evidenceExcerpt = incident.excerpt;
            finding.evidenceIds.append(QStringLiteral("ScriptHookRDR2.log lines %1-%2")
                                           .arg(incident.firstLine)
                                           .arg(incident.lastLine));
            finding.action = QStringLiteral(
                "Disable this mod for one launch and check whether the same freeze returns.");
            for (const auto& source : session.snapshot.sources) {
                if (!source.id.startsWith(QStringLiteral("asi:")) ||
                    source.activation != conflicts::Activation::Enabled)
                    continue;
                if (QFileInfo(source.path)
                        .fileName()
                        .compare(incident.moduleName, Qt::CaseInsensitive) == 0)
                    finding.mods.append(source.id);
            }
            if (finding.mods.isEmpty() && !incident.moduleName.isEmpty())
                finding.mods.append(QStringLiteral("asi:%1").arg(incident.moduleName));
            for (const auto& event : result.events) {
                if (event.artifactId == incident.artifactId && event.line >= incident.firstLine &&
                    event.line <= incident.lastLine)
                    finding.evidenceIds.append(event.id);
            }
            session.findings.append(finding);
        }
        session.warnings.append(result.warnings);
    }
    correlate(session);
    return session;
}
} // namespace diagnostics
