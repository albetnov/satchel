#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <cstdint>
#include <optional>

namespace conflicts {
enum class Activation : std::uint8_t { Enabled, Disabled, Unlisted, Unknown, Missing };
enum class ResourceKind : std::uint8_t { Replacement, Streaming, DataFile };
enum class Resolution : std::uint8_t { Resolved, Unresolved, Unsupported, Missing };

struct Source {
    QString id;
    QString path;
    Activation activation = Activation::Unknown;
    std::optional<int> priority;
    bool synthetic = false;
};
struct Warning {
    QString category;
    QString message;
    QString path;
    int line = 0;
};
struct ResourceClaim {
    QString sourceModId;
    QString physicalPath;
    ResourceKind kind = ResourceKind::Replacement;
    QString canonicalId;
    QString originalGamePath;
    Resolution resolution = Resolution::Unresolved;
    Activation activation = Activation::Unknown;
    std::optional<int> priority;
    QString evidencePath;
    int evidenceLine = 0;
};
struct Finding {
    QString category;
    QString description;
    QString resourceId;
    QStringList sourceModIds;
    QStringList evidencePaths;
    QString expectedWinner;
};
struct ScanResult {
    QList<Source> sources;
    QList<ResourceClaim> claims;
    QList<Finding> findings;
    QList<Warning> warnings;
};
} // namespace conflicts
