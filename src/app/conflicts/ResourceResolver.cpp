#include "ResourceResolver.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

#include <utility>

namespace conflicts {
namespace {
constexpr int MaxLegacyEntries = 20000;
constexpr int MaxLegacyDepth = 64;
constexpr int MaxCaseLookupEntries = 10000;

bool isWithin(const QString& path, const QString& root) {
    const QString cleanPath = QDir::fromNativeSeparators(QDir::cleanPath(path));
    const QString cleanRoot = QDir::fromNativeSeparators(QDir::cleanPath(root));
    return cleanPath == cleanRoot || cleanPath.startsWith(cleanRoot + '/');
}

QString relativeTo(const QString& root, const QString& path) {
    return QDir(root).relativeFilePath(path).replace('\\', '/');
}

void addClaim(const Source& source, const QString& physicalPath, ResourceKind kind,
              const QString& canonicalId, const QString& originalPath, Resolution resolution,
              ScanResult& result, const QString& evidencePath = {}, int evidenceLine = 0) {
    ResourceClaim claim;
    claim.sourceModId = source.id;
    claim.physicalPath = physicalPath;
    claim.kind = kind;
    claim.canonicalId = canonicalId;
    claim.originalGamePath = originalPath;
    claim.resolution = resolution;
    claim.activation = source.activation;
    claim.priority = source.priority;
    claim.evidencePath = evidencePath;
    claim.evidenceLine = evidenceLine;
    result.claims.append(claim);
}

bool isHashNamed(const QString& name) {
    static const QRegularExpression hashName(QStringLiteral("^0x[0-9a-f]{1,16}(?:\\.[^.]+)?$"),
                                             QRegularExpression::CaseInsensitiveOption);
    return hashName.match(name).hasMatch();
}
} // namespace

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool ResourceResolver::resolveSourcePath(const QString& root, const QString& relativePath,
                                         // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
                                         QString* absolutePath, bool* exists, bool* ambiguous) {
    if (exists != nullptr)
        *exists = false;
    if (ambiguous != nullptr)
        *ambiguous = false;
    if (absolutePath == nullptr || relativePath.trimmed().isEmpty())
        return false;
    const QString normalized =
        QString(relativePath.trimmed()).replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (QDir::isAbsolutePath(normalized) || normalized.startsWith(QLatin1Char('/')) ||
        normalized.contains(QLatin1Char(':')))
        return false;

    const QStringList components = normalized.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (components.isEmpty())
        return false;
    for (const QString& component : components) {
        if (component == QStringLiteral("..") || component == QStringLiteral("."))
            return false;
    }

    const QFileInfo rootInfo(root);
    if (rootInfo.isSymLink() || !rootInfo.isDir())
        return false;
    const QString canonicalRoot = rootInfo.canonicalFilePath();
    if (canonicalRoot.isEmpty())
        return false;

    QString current = canonicalRoot;
    for (qsizetype index = 0; index < components.size(); ++index) {
        const QString& requested = components.at(index);
        QString candidate = QDir(current).filePath(requested);
        QFileInfo info(candidate);
        // On case-insensitive filesystems exists() succeeds with the manifest's
        // casing and QFileInfo::fileName() echoes the requested casing, so
        // always resolve against the directory listing to snap components to
        // their on-disk names.
        if (!info.isSymLink()) {
            QStringList matches;
            QDirIterator entries(current, QDir::AllEntries | QDir::Hidden | QDir::System |
                                              QDir::NoDotAndDotDot);
            int visited = 0;
            while (entries.hasNext()) {
                const QString entry = entries.next();
                if (++visited > MaxCaseLookupEntries) {
                    if (ambiguous != nullptr)
                        *ambiguous = true;
                    return false;
                }
                const QString entryName = QFileInfo(entry).fileName();
                if (entryName.compare(requested, Qt::CaseInsensitive) == 0)
                    matches.append(entryName);
                if (matches.size() > 1) {
                    if (ambiguous != nullptr)
                        *ambiguous = true;
                    return false;
                }
            }
            if (matches.size() == 1) {
                candidate = QDir(current).filePath(matches.constFirst());
                info.setFile(candidate);
            } else if (matches.isEmpty() && info.exists()) {
                // Exact-case entry exists but no case-insensitive match was
                // found (should not happen); keep the original candidate.
            }
        }
        current = candidate;
        if (info.isSymLink())
            return false;
        if (!info.exists()) {
            if (exists != nullptr)
                *exists = false;
            for (qsizetype remaining = index + 1; remaining < components.size(); ++remaining)
                current = QDir(current).filePath(components.at(remaining));
            *absolutePath = QDir::cleanPath(current);
            return true;
        }
        if (index + 1 < components.size() && !info.isDir())
            return false;
        const QString canonical = info.canonicalFilePath();
        if (canonical.isEmpty() || !isWithin(canonical, canonicalRoot))
            return false;
        current = canonical;
    }
    const QFileInfo finalInfo(current);
    if (exists != nullptr)
        *exists = finalInfo.exists();
    *absolutePath = QDir::cleanPath(current);
    return true;
}

QString ResourceResolver::canonicalGameResourceId(const QString& gamePath) {
    QString path = gamePath.trimmed().replace(QLatin1Char('\\'), QLatin1Char('/'));
    path.replace(QRegularExpression(QStringLiteral("/+")), QStringLiteral("/"));
    while (path.startsWith(QStringLiteral("./")))
        path.remove(0, 2);
    path = QDir::cleanPath(path);
    if (path == QStringLiteral("."))
        return {};

    // LML's mounted archive notation uses `update:/...`; normalize its separators
    // without flattening archive or virtual mount components.
    const qsizetype colon = path.indexOf(QLatin1Char(':'));
    QString normalized;
    if (colon > 0) {
        const QString mount = path.left(colon).toCaseFolded();
        QString tail = path.mid(colon + 1);
        while (tail.startsWith(QLatin1Char('/')))
            tail.remove(0, 1);
        tail = QDir::cleanPath(tail);
        if (tail == QStringLiteral("."))
            return {};
        normalized = mount + QStringLiteral(":/") + tail;
    } else {
        while (path.startsWith(QLatin1Char('/')))
            path.remove(0, 1);
        const QString foldedPath = path.toCaseFolded();
        if (foldedPath.startsWith(QStringLiteral("update/"))) {
            normalized = QStringLiteral("update:/") + path.mid(QStringLiteral("update/").size());
        } else if (foldedPath.startsWith(QStringLiteral("update_1/"))) {
            normalized = QStringLiteral("update:/") + path.mid(QStringLiteral("update_1/").size());
        } else {
            normalized = std::move(path);
        }
    }
    if (normalized.isEmpty() || normalized == QStringLiteral("..") ||
        normalized.startsWith(QStringLiteral("../")) || normalized.contains(QStringLiteral("/../")))
        return {};
    return QStringLiteral("game:") + normalized.toCaseFolded();
}

QString ResourceResolver::canonicalStreamingId(const QString& resourceName) {
    QString name = resourceName.trimmed().replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (name.contains(QLatin1Char('/')) || name.contains(QLatin1Char(':')) ||
        name == QStringLiteral(".") || name == QStringLiteral("..") || isHashNamed(name))
        return {};
    return QStringLiteral("stream:") + name.toCaseFolded();
}

void ResourceResolver::scanLegacy(const Source& source, ResourceKind kind, ScanResult& result) {
    const QString root = source.synthetic ? source.path
                                          : QDir(source.path)
                                                .filePath(kind == ResourceKind::Streaming
                                                              ? QStringLiteral("stream")
                                                              : QStringLiteral("replace"));
    const QFileInfo rootInfo(root);
    if (!rootInfo.exists())
        return;
    if (rootInfo.isSymLink() || !rootInfo.isDir()) {
        result.warnings.append(
            {QStringLiteral("unsafe_legacy_directory"),
             QStringLiteral("Legacy LML resource directory is not a safe directory."), root, 0});
        return;
    }
    const QString canonicalRoot = rootInfo.canonicalFilePath();
    if (canonicalRoot.isEmpty())
        return;

    const QString scanRoot = source.synthetic ? source.path : canonicalRoot;
    const QString actualRoot = QFileInfo(scanRoot).canonicalFilePath();
    if (actualRoot.isEmpty() || !QFileInfo(actualRoot).isDir())
        return;
    int visited = 0;
    QStringList pending{actualRoot};
    while (!pending.isEmpty()) {
        const QString directory = pending.takeLast();
        const QFileInfoList entries = QDir(directory).entryInfoList(
            QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
            QDir::Name);
        for (const QFileInfo& info : entries) {
            const QString filePath = info.absoluteFilePath();
            if (++visited > MaxLegacyEntries) {
                result.warnings.append(
                    {QStringLiteral("traversal_limit"),
                     QStringLiteral("Legacy LML resource scan reached its entry limit."),
                     actualRoot, 0});
                pending.clear();
                break;
            }
            if (info.isSymLink()) {
                result.warnings.append({QStringLiteral("unsafe_legacy_file"),
                                        QStringLiteral("A symbolic link was skipped."), filePath,
                                        0});
                continue;
            }
            const QString canonical = info.canonicalFilePath();
            if (canonical.isEmpty() || !isWithin(canonical, actualRoot)) {
                result.warnings.append(
                    {QStringLiteral("unsafe_legacy_file"),
                     QStringLiteral("An entry outside the legacy resource directory was skipped."),
                     filePath, 0});
                continue;
            }
            if (info.isDir()) {
                if (QDir(actualRoot).relativeFilePath(canonical).count(QLatin1Char('/')) + 1 >=
                    MaxLegacyDepth) {
                    result.warnings.append(
                        {QStringLiteral("traversal_depth_limit"),
                         QStringLiteral("A legacy resource directory exceeded the depth limit."),
                         filePath, 0});
                } else {
                    pending.append(canonical);
                }
                continue;
            }
            if (!info.isFile())
                continue;
            const QString rel = relativeTo(actualRoot, canonical);

            QString id;
            QString original;
            Resolution resolution = Resolution::Unresolved;
            if (kind == ResourceKind::Streaming) {
                original = info.fileName();
                // A legacy stream basename may be a resource name or an alias. The
                // scanner has no evidence here to prove that it is the game identity.
            } else {
                original = rel;
                // The legacy replace tree mirrors the virtual game layout. Keeping every
                // component prevents unrelated archive paths from collapsing by basename.
                id = canonicalGameResourceId(rel);
                if (!id.isEmpty())
                    resolution = Resolution::Resolved;
            }
            addClaim(source, canonical,
                     kind == ResourceKind::Streaming ? ResourceKind::Streaming
                                                     : ResourceKind::Replacement,
                     id, original, resolution, result);
            if (resolution == Resolution::Unresolved) {
                result.warnings.append(
                    {QStringLiteral("unresolved_resource"),
                     QStringLiteral("The legacy resource has no reliable game-resource identity."),
                     canonical, 0});
            }
        }
    }
}
} // namespace conflicts
