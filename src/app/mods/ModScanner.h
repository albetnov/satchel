#pragma once

#include <QString>
#include <QVariantMap>

class ModScanner final {
  public:
    static QVariantMap scan(const QString& gamePath);
};
