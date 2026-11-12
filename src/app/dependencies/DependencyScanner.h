#pragma once

#include "DependencyScanResult.h"
#include <QString>

class DependencyScanner final {
  public:
    static DependencyScanResult scan(const QString& gamePath);
};
