#include "LmlManifestParser.h"

#include "ResourceResolver.h"

#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QXmlStreamReader>

namespace conflicts {
namespace {
constexpr qint64 MaxManifestBytes = 8LL * 1024 * 1024;
constexpr int MaxXmlDepth = 128;

QString tagName(const QDomElement& element) {
    return element.tagName().section(QLatin1Char(':'), -1).toCaseFolded();
}

QList<QDomElement> childElements(const QDomElement& parent, const QString& name) {
    QList<QDomElement> matches;
    for (QDomNode node = parent.firstChild(); !node.isNull(); node = node.nextSibling()) {
        if (!node.isElement())
            continue;
        const QDomElement element = node.toElement();
        if (tagName(element) == name.toCaseFolded())
            matches.append(element);
    }
    return matches;
}

QString childText(const QDomElement& parent, const QString& name) {
    const auto matches = childElements(parent, name);
    return matches.size() == 1 ? matches.constFirst().text().trimmed() : QString();
}

void addWarning(ScanResult& result, const QString& category, const QString& message,
                const QString& path, int line = 0) {
    result.warnings.append({category, message, path, line});
}

void addClaim(const Source& source, const QString& physicalPath, const ResourceKind kind,
              const QString& gamePath, const Resolution resolution, const QString& manifestPath,
              const int line, ScanResult& result) {
    ResourceClaim claim;
    claim.sourceModId = source.id;
    claim.physicalPath = physicalPath;
    claim.kind = kind;
    claim.originalGamePath = gamePath;
    claim.canonicalId.clear();
    claim.resolution = resolution;
    if (resolution == Resolution::Resolved) {
        if (gamePath.contains(QLatin1Char('/')) || gamePath.contains(QLatin1Char(':'))) {
            claim.canonicalId = ResourceResolver::canonicalGameResourceId(gamePath);
        }
        if (claim.canonicalId.isEmpty())
            claim.resolution = Resolution::Unresolved;
    }
    claim.activation = source.activation;
    claim.priority = source.priority;
    claim.evidencePath = manifestPath;
    claim.evidenceLine = line;
    result.claims.append(claim);
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
void addFileClaim(const Source& source, const QString& relativeSource, const QString& target,
                  ResourceKind kind, const QString& manifestPath, int line, ScanResult& result) {
    QString absolute;
    bool exists = false;
    bool ambiguous = false;
    if (!ResourceResolver::resolveSourcePath(source.path, relativeSource, &absolute, &exists,
                                             &ambiguous)) {
        if (ambiguous) {
            addWarning(result, QStringLiteral("ambiguous_source_path"),
                       QStringLiteral("A manifest source path could not be resolved uniquely "
                                      "and was left unresolved."),
                       manifestPath, line);
            return;
        }
        addWarning(result, QStringLiteral("unsafe_manifest_path"),
                   QStringLiteral("A manifest source path was absolute, traversed outside the mod, "
                                  "or crossed a symbolic link."),
                   manifestPath, line);
        return;
    }

    if (exists && !QFileInfo(absolute).isFile()) {
        addWarning(result, QStringLiteral("unsupported_mapping"),
                   QStringLiteral("A file resource path does not name a regular file."), absolute,
                   line);
        return;
    }

    const Resolution resolution = !exists             ? Resolution::Missing
                                  : !target.isEmpty() ? Resolution::Resolved
                                                      : Resolution::Unresolved;
    addClaim(source, absolute, kind, target, resolution, manifestPath, line, result);
    if (!exists) {
        addWarning(result, QStringLiteral("missing_resource"),
                   QStringLiteral("A manifest references a source file that does not exist."),
                   absolute, line);
    } else if (resolution == Resolution::Unresolved) {
        addWarning(
            result, QStringLiteral("unresolved_resource"),
            QStringLiteral("The manifest entry does not identify a unique game-resource target."),
            manifestPath, line);
    }
}

void unsupportedRelevantTags(const QDomElement& element, const QString& manifestPath,
                             ScanResult& result) {
    static const QSet<QString> unsupported = {
        QStringLiteral("fileentryreplacement"), QStringLiteral("resourcelua"),
        QStringLiteral("dlcrpf"), QStringLiteral("resourcefolders")};
    const QString name = tagName(element);
    if (unsupported.contains(name)) {
        addWarning(result, QStringLiteral("unsupported_mapping"),
                   QStringLiteral("This relevant LML construct is not interpreted by the scanner."),
                   manifestPath, element.lineNumber());
    }
    if (name == QStringLiteral("resourcegroups")) {
        addWarning(result, QStringLiteral("unsupported_activation"),
                   QStringLiteral("Resource-group activation is not interpreted; claims inside "
                                  "groups have unknown activation."),
                   manifestPath, element.lineNumber());
    }
    for (QDomNode node = element.firstChild(); !node.isNull(); node = node.nextSibling()) {
        if (node.isElement())
            unsupportedRelevantTags(node.toElement(), manifestPath, result);
    }
}

void parseSingle(const Source& source, const QDomElement& element, const QString& manifestPath,
                 ResourceKind kind, ScanResult& result) {
    const QString text = element.text().trimmed();
    const QString filePath = childText(element, QStringLiteral("filepath"));
    const auto gamePathNodes = childElements(element, QStringLiteral("gamepath"));

    QString sourcePath = filePath;
    if (sourcePath.isEmpty() && gamePathNodes.isEmpty())
        sourcePath = text;
    if (sourcePath.isEmpty()) {
        addWarning(result, QStringLiteral("unsupported_mapping"),
                   QStringLiteral("A resource entry has no supported source file path."),
                   manifestPath, element.lineNumber());
        return;
    }

    if (!gamePathNodes.isEmpty()) {
        for (const QDomElement& gamePathNode : gamePathNodes) {
            const QString rawTarget = gamePathNode.text().trimmed();
            if (ResourceResolver::canonicalGameResourceId(rawTarget).isEmpty() ||
                (!rawTarget.contains(QLatin1Char('/')) && !rawTarget.contains(QLatin1Char('\\')) &&
                 !rawTarget.contains(QLatin1Char(':')))) {
                addWarning(result, QStringLiteral("unsupported_mapping"),
                           QStringLiteral(
                               "A declared game path is malformed or lacks a full virtual path."),
                           manifestPath, gamePathNode.lineNumber());
                addFileClaim(source, sourcePath, {}, kind, manifestPath, gamePathNode.lineNumber(),
                             result);
            } else {
                addFileClaim(source, sourcePath, rawTarget, kind, manifestPath,
                             gamePathNode.lineNumber(), result);
            }
        }
        return;
    }

    addFileClaim(source, sourcePath, {}, kind, manifestPath, element.lineNumber(), result);
}

void parseFolder(const Source& source, const QDomElement& element, const QString& manifestPath,
                 ResourceKind kind, ScanResult& result) {
    const QString text = element.text().trimmed();
    const QString filePath = childText(element, QStringLiteral("filepath"));
    const auto gamePathNodes = childElements(element, QStringLiteral("gamepath"));
    if (gamePathNodes.size() > 1) {
        addWarning(result, QStringLiteral("unsupported_mapping"),
                   QStringLiteral(
                       "A folder resource contains multiple game paths and was left unresolved."),
                   manifestPath, element.lineNumber());
        return;
    }
    const QString sourceDir = !filePath.isEmpty() ? filePath : text;
    if (sourceDir.isEmpty()) {
        addWarning(result, QStringLiteral("unsupported_mapping"),
                   QStringLiteral("A folder resource has no supported source directory."),
                   manifestPath, element.lineNumber());
        return;
    }
    QString absoluteDir;
    bool exists = false;
    bool ambiguous = false;
    if (!ResourceResolver::resolveSourcePath(source.path, sourceDir, &absoluteDir, &exists,
                                             &ambiguous)) {
        if (ambiguous) {
            addWarning(result, QStringLiteral("ambiguous_source_path"),
                       QStringLiteral("A manifest source directory could not be resolved "
                                      "uniquely and was left unresolved."),
                       manifestPath, element.lineNumber());
            return;
        }
        addWarning(result, QStringLiteral("unsafe_manifest_path"),
                   QStringLiteral("A manifest folder path was absolute, traversed outside the mod, "
                                  "or crossed a symbolic link."),
                   manifestPath, element.lineNumber());
        return;
    }
    if (!exists) {
        ResourceClaim claim;
        claim.sourceModId = source.id;
        claim.physicalPath = absoluteDir;
        claim.kind = kind;
        claim.resolution = Resolution::Missing;
        claim.activation = source.activation;
        claim.priority = source.priority;
        claim.evidencePath = manifestPath;
        claim.evidenceLine = element.lineNumber();
        result.claims.append(claim);
        addWarning(
            result, QStringLiteral("missing_resource"),
            QStringLiteral("A manifest references a resource directory that does not exist."),
            absoluteDir, element.lineNumber());
        return;
    }
    if (!QFileInfo(absoluteDir).isDir()) {
        addWarning(result, QStringLiteral("unsupported_mapping"),
                   QStringLiteral("A folder resource path does not name a directory."), absoluteDir,
                   element.lineNumber());
        return;
    }

    // LML documents FileReplacements as matching names, and StreamingFiles as a
    // registration collection. For RDR2, only a streaming filename with a non-hash
    // name is mapped here. A folder GamePath prefix is not enough to infer each
    // target's full virtual identity without confirmed format semantics.
    if (!gamePathNodes.isEmpty() || kind == ResourceKind::Replacement) {
        addWarning(result, QStringLiteral("unsupported_mapping"),
                   QStringLiteral("Folder target mapping is ambiguous; the directory was not "
                                  "expanded into guessed identities."),
                   manifestPath, element.lineNumber());
        return;
    }
    ResourceClaim claim;
    claim.sourceModId = source.id;
    claim.physicalPath = absoluteDir;
    claim.kind = kind;
    claim.resolution = Resolution::Unresolved;
    claim.activation = source.activation;
    claim.priority = source.priority;
    claim.evidencePath = manifestPath;
    claim.evidenceLine = element.lineNumber();
    result.claims.append(claim);
    addWarning(result, QStringLiteral("unresolved_resource"),
               QStringLiteral("Streaming folder entries are not assigned guessed game identities."),
               absoluteDir, element.lineNumber());
}

void processTree(const Source& source, const QDomElement& element, const QString& manifestPath,
                 ScanResult& result, bool insideResourceGroup = false) {
    Source claimSource = source;
    if (insideResourceGroup)
        claimSource.activation = Activation::Unknown;
    const QString name = tagName(element);
    if (name == QStringLiteral("filereplacement")) {
        parseSingle(claimSource, element, manifestPath, ResourceKind::Replacement, result);
    } else if (name == QStringLiteral("streamingfile")) {
        parseSingle(claimSource, element, manifestPath, ResourceKind::Streaming, result);
    } else if (name == QStringLiteral("datafile")) {
        const QString sourcePath = element.text().trimmed();
        const QString type = element.attribute(QStringLiteral("type")).trimmed();
        if (type.isEmpty()) {
            addWarning(
                result, QStringLiteral("unsupported_mapping"),
                QStringLiteral("A data-file registration without a type is left unresolved."),
                manifestPath, element.lineNumber());
        }
        const qsizetype initialClaims = result.claims.size();
        addFileClaim(claimSource, sourcePath, {}, ResourceKind::DataFile, manifestPath,
                     element.lineNumber(), result);
        if (result.claims.size() > initialClaims && !type.isEmpty())
            result.claims.last().originalGamePath = QStringLiteral("datafile type: ") + type;
    } else if (name == QStringLiteral("filereplacements")) {
        parseFolder(claimSource, element, manifestPath, ResourceKind::Replacement, result);
    } else if (name == QStringLiteral("streamingfiles")) {
        parseFolder(claimSource, element, manifestPath, ResourceKind::Streaming, result);
    } else if (name == QStringLiteral("datafiles")) {
        parseFolder(claimSource, element, manifestPath, ResourceKind::DataFile, result);
    }

    for (QDomNode node = element.firstChild(); !node.isNull(); node = node.nextSibling()) {
        if (node.isElement())
            processTree(source, node.toElement(), manifestPath, result,
                        insideResourceGroup || name == QStringLiteral("resourcegroup"));
    }
}
} // namespace

void LmlManifestParser::parse(const Source& source, ScanResult& result) {
    const QString manifestPath = QDir(source.path).filePath(QStringLiteral("install.xml"));
    const QFileInfo manifestInfo(manifestPath);
    if (manifestInfo.isSymLink() || !manifestInfo.exists() || !manifestInfo.isFile()) {
        addWarning(result, QStringLiteral("missing_manifest"),
                   QStringLiteral("The LML install.xml file is missing or is not a regular file."),
                   manifestPath);
        return;
    }
    if (manifestInfo.size() < 0 || manifestInfo.size() > MaxManifestBytes) {
        addWarning(result, QStringLiteral("manifest_size_limit"),
                   QStringLiteral("The LML manifest exceeds the supported size limit."),
                   manifestPath);
        return;
    }
    QFile file(manifestPath);
    if (!file.open(QIODevice::ReadOnly)) {
        addWarning(result, QStringLiteral("manifest_read_error"),
                   QStringLiteral("The LML manifest could not be read."), manifestPath);
        return;
    }
    const QByteArray bytes = file.read(MaxManifestBytes + 1);
    if (bytes.size() > MaxManifestBytes) {
        addWarning(result, QStringLiteral("manifest_size_limit"),
                   QStringLiteral("The LML manifest exceeds the supported size limit."),
                   manifestPath);
        return;
    }
    QXmlStreamReader stream(bytes);
    stream.setEntityExpansionLimit(1024);
    int depth = 0;
    while (!stream.atEnd()) {
        const QXmlStreamReader::TokenType token = stream.readNext();
        if (token == QXmlStreamReader::DTD) {
            addWarning(
                result, QStringLiteral("unsafe_xml_declaration"),
                QStringLiteral("DTD and entity declarations are not accepted in LML manifests."),
                manifestPath, static_cast<int>(stream.lineNumber()));
            return;
        }
        if (token == QXmlStreamReader::StartElement && ++depth > MaxXmlDepth) {
            addWarning(result, QStringLiteral("manifest_depth_limit"),
                       QStringLiteral("The LML manifest exceeds the supported XML nesting depth."),
                       manifestPath, static_cast<int>(stream.lineNumber()));
            return;
        }
        if (token == QXmlStreamReader::EndElement)
            --depth;
    }
    if (stream.hasError()) {
        addWarning(result, QStringLiteral("malformed_manifest"),
                   QStringLiteral("The LML manifest contains malformed XML."), manifestPath,
                   static_cast<int>(stream.lineNumber()));
        return;
    }

    QDomDocument document;
    const auto parseResult =
        document.setContent(bytes, QDomDocument::ParseOption::PreserveSpacingOnlyNodes);
    if (!parseResult) {
        addWarning(result, QStringLiteral("malformed_manifest"),
                   QStringLiteral("The LML manifest contains malformed XML."), manifestPath,
                   static_cast<int>(parseResult.errorLine));
        return;
    }
    const QDomElement root = document.documentElement();
    if (root.isNull()) {
        addWarning(result, QStringLiteral("malformed_manifest"),
                   QStringLiteral("The LML manifest has no document element."), manifestPath);
        return;
    }
    if (tagName(root) != QStringLiteral("easyinstall")) {
        addWarning(result, QStringLiteral("unsupported_manifest_root"),
                   QStringLiteral("The manifest root is not the documented LML install format; "
                                  "recognized entries are interpreted conservatively."),
                   manifestPath, root.lineNumber());
    }
    unsupportedRelevantTags(root, manifestPath, result);
    processTree(source, root, manifestPath, result);
}
} // namespace conflicts
