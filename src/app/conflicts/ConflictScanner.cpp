#include "ConflictScanner.h"

#include "ConflictAnalyzer.h"
#include "LmlManifestParser.h"
#include "ModDiscovery.h"
#include "ResourceResolver.h"

conflicts::ScanResult ConflictScanner::scan(const QString& gamePath) {
    conflicts::ScanResult result;
    ModDiscovery::discover(gamePath, result);
    for (const auto& source : result.sources) {
        if (source.synthetic) {
            const auto kind = source.id == QStringLiteral("legacy:stream")
                                  ? conflicts::ResourceKind::Streaming
                                  : conflicts::ResourceKind::Replacement;
            conflicts::ResourceResolver::scanLegacy(source, kind, result);
        } else if (source.id.startsWith(QStringLiteral("lml:")) &&
                   source.activation != conflicts::Activation::Missing) {
            conflicts::LmlManifestParser::parse(source, result);
        }
    }
    conflicts::ConflictAnalyzer::analyze(result);
    return result;
}
