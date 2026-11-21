#include "DiagnosticReportJson.h"
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace diagnostics {
namespace {
QString activation(conflicts::Activation state) {
    switch (state) {
    case conflicts::Activation::Enabled:
        return "enabled";
    case conflicts::Activation::Disabled:
        return "disabled";
    case conflicts::Activation::Unlisted:
        return "unlisted";
    case conflicts::Activation::Missing:
        return "missing";
    case conflicts::Activation::Unknown:
        return "unknown";
    }
    return "unknown";
}
QJsonArray strings(const QStringList& values) { return QJsonArray::fromStringList(values); }
} // namespace
QByteArray reportJson(const Session& session) {
    QJsonArray mods, artifacts, events, findings, conflicts, warnings, evidence, actions;
    for (const auto& source : session.snapshot.sources) {
        QJsonObject mod{{"id", source.id},
                        {"activation", activation(source.activation)},
                        {"synthetic", source.synthetic}};
        if (source.priority)
            mod.insert("priority", *source.priority);
        mods.append(mod);
    }
    for (const auto& artifact : session.artifacts)
        artifacts.append(
            QJsonObject{{"id", artifact.id},
                        {"type", artifact.type},
                        {"format", artifact.format},
                        {"size", artifact.size},
                        {"modifiedAt", artifact.modified.toString(Qt::ISODate)},
                        {"location", "[redacted]/" + QFileInfo(artifact.path).fileName()}});
    for (const auto& event : session.events)
        events.append(QJsonObject{{"id", event.id},
                                  {"category", event.category},
                                  {"severity", event.severity},
                                  {"sourceCollector", event.collector},
                                  {"artifactId", event.artifactId},
                                  {"line", event.line}});
    for (const auto& finding : session.findings)
        findings.append(QJsonObject{{"id", finding.id},
                                    {"category", finding.category},
                                    {"severity", finding.severity},
                                    {"evidenceStrength", finding.strength},
                                    {"title", finding.title},
                                    {"description", finding.description},
                                    {"affectedMods", strings(finding.mods)},
                                    {"affectedResources", strings(finding.resources)},
                                    {"evidenceIds", strings(finding.evidenceIds)},
                                    {"suggestedAction", finding.action}});
    evidence = events;
    int findingNumber = 0;
    for (const auto& finding : session.snapshot.findings) {
        const QString findingId = QStringLiteral("static-%1").arg(++findingNumber);
        QJsonArray evidenceIds;
        int evidenceNumber = 0;
        for (const auto& path : finding.evidencePaths) {
            const QString evidenceId = findingId + QStringLiteral("-e%1").arg(++evidenceNumber);
            evidenceIds.append(evidenceId);
            evidence.append(QJsonObject{{"id", evidenceId},
                                        {"type", "static_source"},
                                        {"location", "[redacted]/" + QFileInfo(path).fileName()}});
        }
        const bool potential = finding.category == "POTENTIAL_DATA_CONFLICT";
        const QString action = potential
                                   ? QStringLiteral("Review the affected data definitions.")
                                   : QStringLiteral("Inspect the affected resource replacements.");
        conflicts.append(QJsonObject{
            {"id", findingId},
            {"category", finding.category},
            {"severity", "info"},
            {"title", "Static resource finding"},
            {"description", "The static scanner identified overlapping resources."},
            {"affectedResources", QJsonArray{finding.resourceId}},
            {"affectedMods", strings(finding.sourceModIds)},
            {"expectedWinner", finding.expectedWinner},
            {"evidenceIds", evidenceIds},
            {"suggestedAction", action},
            {"evidenceStrength", potential ? "possible_association" : "confirmed_static_fact"}});
    }
    for (const auto& warning : session.snapshot.warnings)
        warnings.append(QJsonObject{
            {"category", warning.category},
            {"message", "Scanner reported a warning; inspect the local scan for details."}});
    for (const auto& warning : session.warnings)
        warnings.append(QJsonObject{{"category", "COLLECTION_NOTE"},
                                    {"message", warning.section(QLatin1Char(':'), 0, 0)}});
    QJsonObject report{{"schemaVersion", 1},
                       {"reportId", session.id},
                       {"generatedAt", session.generatedAt.toString(Qt::ISODate)},
                       {"platform", session.platform},
                       {"gameContext", QJsonObject{{"gameDirectory", "[redacted]"},
                                                   {"sessionAssociation", "uncertain"}}},
                       {"modInventorySnapshot", mods},
                       {"artifacts", artifacts},
                       {"events", events},
                       {"conflictFindings", conflicts},
                       {"runtimeFindings", findings},
                       {"evidence", evidence},
                       {"warnings", warnings},
                       {"suggestedActions", actions}};
    return QJsonDocument(report).toJson(QJsonDocument::Indented);
}
} // namespace diagnostics
