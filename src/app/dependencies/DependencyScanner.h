#pragma once

#include "DependencyScanResult.h"
#include <QString>

class DependencyScanner final {
  public:
    static DependencyScanResult scan(const QString& gamePath);
    static QString dinput8LoaderFile(const QString& gamePath);
    static bool hasDinput8Loader(const QString& gamePath);
};
