#pragma once

#include "ConflictScanTypes.h"

namespace conflicts {
class ResourceResolver final {
  public:
    static void scanLegacy(const Source& source, ResourceKind kind, ScanResult& result);

    // Resolves a manifest path below the mod root. Symlinks and traversal are rejected.
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    static bool resolveSourcePath(const QString& root, const QString& relativePath,
                                  QString* absolutePath, bool* exists = nullptr,
                                  bool* ambiguous = nullptr);
    static QString canonicalGameResourceId(const QString& gamePath);
    static QString canonicalStreamingId(const QString& resourceName);
};
} // namespace conflicts
