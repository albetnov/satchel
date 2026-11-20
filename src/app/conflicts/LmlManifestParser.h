#pragma once

#include "ConflictScanTypes.h"

namespace conflicts {
class LmlManifestParser final {
  public:
    static void parse(const Source& source, ScanResult& result);
};
} // namespace conflicts
