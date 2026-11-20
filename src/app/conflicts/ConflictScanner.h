#pragma once

#include "ConflictScanTypes.h"

class ConflictScanner final {
  public:
    static conflicts::ScanResult scan(const QString& gamePath);
};
