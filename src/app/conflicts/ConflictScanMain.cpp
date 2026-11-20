#include "ConflictScanMain.h"
#include "ConflictScanner.h"

#include <QCoreApplication>
#include <QTextStream>

int runConflictScan(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    QTextStream err(stderr);
    if (app.arguments().size() != 3) {
        err << "Usage: rdr2-mod-manager --scan-conflicts <game-directory>\n";
        return 2;
    }
    const auto result = ConflictScanner::scan(app.arguments().at(2));
    for (const auto& finding : result.findings) {
        out << finding.category << ": " << finding.description << '\n';
        for (const auto& source : finding.sourceModIds)
            out << "  source: " << source << '\n';
        for (const auto& evidence : finding.evidencePaths)
            out << "  evidence: " << evidence << '\n';
        if (!finding.resourceId.isEmpty())
            out << "  resource: " << finding.resourceId << '\n';
        if (!finding.expectedWinner.isEmpty())
            out << "  expected winner: " << finding.expectedWinner << '\n';
    }
    for (const auto& warning : result.warnings)
        out << "WARNING " << warning.category << ": " << warning.message << " [" << warning.path
            << ":" << warning.line << "]\n";
    out << result.sources.size() << " sources, " << result.claims.size() << " claims, "
        << result.findings.size() << " findings, " << result.warnings.size() << " warnings\n";
    for (const auto& warning : result.warnings) {
        if (warning.category == QLatin1String("INVALID_DIRECTORY"))
            return 1;
    }
    return 0;
}
