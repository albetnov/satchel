#pragma once

#include "ConflictScanTypes.h"

class ModDiscovery final {
  public:
    static void discover(const QString& gamePath, conflicts::ScanResult& result);
};
