#include "DiagnosticCorrelator.h"
#include <QFileInfo>
#include <QHash>
#include <QUuid>

namespace diagnostics {
void correlate(Session& session) {
    QHash<QString, QStringList> resources;
    QHash<QString, QStringList> modules;
    for (const auto& claim : session.snapshot.claims) {
        if (claim.resolution == conflicts::Resolution::Resolved &&
            claim.activation == conflicts::Activation::Enabled && !claim.canonicalId.isEmpty())
            resources[claim.canonicalId].append(claim.sourceModId);
    }
    for (const auto& source : session.snapshot.sources) {
        if (source.activation == conflicts::Activation::Enabled && source.id.startsWith("asi:"))
            modules[QFileInfo(source.path).fileName().toCaseFolded()].append(source.id);
    }
    for (const auto& event : session.events) {
        if (event.category == QStringLiteral("script_exception"))
            continue;
        QStringList matches;
        if (!event.resourceId.isEmpty())
            matches = resources.value(event.resourceId);
        if (!event.moduleName.isEmpty())
            matches.append(modules.value(event.moduleName.toCaseFolded()));
        matches.removeDuplicates();
        if (matches.size() != 1)
            continue;
        Finding finding;
        finding.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        finding.category = "EVIDENCE_ASSOCIATION";
        finding.severity = "info";
        finding.strength = "possible_association";
        finding.title = "Diagnostic reference matches an active source";
        finding.description = "A diagnostic reference matches this source; causation is unknown.";
        finding.mods = matches;
        if (!event.resourceId.isEmpty())
            finding.resources.append(event.resourceId);
        finding.evidenceIds.append(event.id);
        session.findings.append(finding);
    }
}
} // namespace diagnostics
