#include "ConflictAnalyzer.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>

namespace conflicts {
namespace {
constexpr qint64 HashChunkSize = 256LL * 1024LL;

bool isActive(const ResourceClaim& claim) { return claim.activation == Activation::Enabled; }

QString findingResourceId(const ResourceClaim& claim) {
    if (!claim.canonicalId.isEmpty())
        return claim.canonicalId;
    if (!claim.originalGamePath.isEmpty())
        return claim.originalGamePath;
    return claim.physicalPath;
}

void appendUnique(QStringList& values, const QString& value) {
    if (!value.isEmpty() && !values.contains(value))
        values.append(value);
}

void appendClaimFinding(ScanResult& result, const ResourceClaim& claim, const QString& category,
                        const QString& description) {
    Finding finding;
    finding.category = category;
    finding.description = description;
    finding.resourceId = findingResourceId(claim);
    appendUnique(finding.sourceModIds, claim.sourceModId);
    appendUnique(finding.evidencePaths, claim.evidencePath);
    appendUnique(finding.evidencePaths, claim.physicalPath);
    result.findings.append(finding);
}

QString hashFile(const QString& path, QString& error) {
    const QFileInfo before(path);
    if (!before.exists() || !before.isFile()) {
        error = QStringLiteral("The replacement file is unavailable.");
        return {};
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        error = file.errorString();
        return {};
    }

    QCryptographicHash hash(QCryptographicHash::Sha256);
    while (!file.atEnd()) {
        const QByteArray chunk = file.read(HashChunkSize);
        if (chunk.isEmpty() && file.error() != QFileDevice::NoError) {
            error = file.errorString();
            return {};
        }
        hash.addData(chunk);
    }
    if (file.error() != QFileDevice::NoError) {
        error = file.errorString();
        return {};
    }
    const QFileInfo after(path);
    if (!after.exists() || !after.isFile() || before.size() != after.size() ||
        before.lastModified() != after.lastModified()) {
        error = QStringLiteral("The replacement file changed while it was being hashed.");
        return {};
    }
    return QString::fromLatin1(hash.result().toHex());
}

QString cacheKey(const QFileInfo& info) {
    return info.absoluteFilePath() + QLatin1Char('\n') + QString::number(info.size()) +
           QLatin1Char('\n') + QString::number(info.lastModified().toMSecsSinceEpoch());
}

void appendCollisionFinding(ScanResult& result, const QList<const ResourceClaim*>& claims,
                            const QString& category, const QString& description) {
    Finding finding;
    finding.category = category;
    finding.description = description;
    finding.resourceId = claims.first()->canonicalId;
    for (const ResourceClaim* claim : claims) {
        appendUnique(finding.sourceModIds, claim->sourceModId);
        appendUnique(finding.evidencePaths, claim->evidencePath);
        appendUnique(finding.evidencePaths, claim->physicalPath);
    }
    if (finding.sourceModIds.size() < 2)
        return;
    result.findings.append(finding);
}

bool hasMultipleSources(const QList<const ResourceClaim*>& claims) {
    QSet<QString> sourceIds;
    for (const ResourceClaim* claim : claims) {
        if (!claim->sourceModId.isEmpty())
            sourceIds.insert(claim->sourceModId);
    }
    return sourceIds.size() > 1;
}
} // namespace

void ConflictAnalyzer::analyze(ScanResult& result) {
    result.findings.clear();
    QHash<QString, QList<const ResourceClaim*>> replacementClaims;
    QHash<QString, QList<const ResourceClaim*>> dataFileClaims;
    QHash<QString, QString> hashCache;
    QSet<QString> hashFailures;

    for (const ResourceClaim& claim : result.claims) {
        switch (claim.resolution) {
        case Resolution::Missing:
            appendClaimFinding(
                result, claim, QStringLiteral("MISSING_RESOURCE"),
                QStringLiteral("The manifest references a source file that is missing."));
            continue;
        case Resolution::Unsupported:
            appendClaimFinding(
                result, claim, QStringLiteral("UNSUPPORTED_MAPPING"),
                QStringLiteral("The manifest mapping is relevant but not supported."));
            continue;
        case Resolution::Unresolved:
            appendClaimFinding(
                result, claim, QStringLiteral("UNRESOLVED_RESOURCE"),
                QStringLiteral("The effective game resource could not be determined confidently."));
            continue;
        case Resolution::Resolved:
            break;
        }

        if (!isActive(claim) || claim.canonicalId.isEmpty())
            continue;
        if (claim.kind == ResourceKind::DataFile)
            dataFileClaims[claim.canonicalId].append(&claim);
        else
            replacementClaims[claim.canonicalId].append(&claim);
    }

    for (auto it = dataFileClaims.cbegin(); it != dataFileClaims.cend(); ++it) {
        appendCollisionFinding(result, it.value(), QStringLiteral("POTENTIAL_DATA_CONFLICT"),
                               QStringLiteral("Multiple active data-file registrations target the "
                                              "same resource; their interaction is unknown."));
    }

    for (auto it = replacementClaims.cbegin(); it != replacementClaims.cend(); ++it) {
        const QList<const ResourceClaim*>& claims = it.value();
        if (claims.size() < 2 || !hasMultipleSources(claims))
            continue;

        bool allHashesAvailable = true;
        QSet<QString> distinctHashes;
        for (const ResourceClaim* claim : claims) {
            QFileInfo info(claim->physicalPath);
            info.refresh();
            const QString key = cacheKey(info);
            if (hashFailures.contains(key)) {
                allHashesAvailable = false;
                continue;
            }
            QString hash = hashCache.value(key);
            if (hash.isEmpty()) {
                QString error;
                hash = hashFile(info.absoluteFilePath(), error);
                if (hash.isEmpty()) {
                    hashFailures.insert(key);
                    allHashesAvailable = false;
                    result.warnings.append(
                        {QStringLiteral("HASH_ERROR"),
                         QStringLiteral("Could not hash replacement contents: %1").arg(error),
                         claim->physicalPath, 0});
                    continue;
                }
                hashCache.insert(key, hash);
            }
            distinctHashes.insert(hash);
        }

        QString category;
        QString description;
        if (distinctHashes.size() > 1) {
            category = QStringLiteral("RESOURCE_OVERWRITE");
            description = QStringLiteral("Active replacements target the same game resource but "
                                         "contain different contents.");
        } else if (allHashesAvailable && distinctHashes.size() == 1) {
            category = QStringLiteral("IDENTICAL_DUPLICATE");
            description = QStringLiteral("Active replacements target the same game resource and "
                                         "contain identical contents.");
        } else {
            continue;
        }
        appendCollisionFinding(result, claims, category, description);
    }
}
} // namespace conflicts
