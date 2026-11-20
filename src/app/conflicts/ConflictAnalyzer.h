#pragma once

#include "ConflictScanTypes.h"

namespace conflicts {
class ConflictAnalyzer final {
  public:
    static void analyze(ScanResult& result);
};
} // namespace conflicts
