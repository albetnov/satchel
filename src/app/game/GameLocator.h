#pragma once

#include <QString>

class GameLocator final {
  public:
    static QString detectGamePath();
    static QString validateGamePath(const QString& path);
};
