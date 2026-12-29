#pragma once

#include "SecretStore.h"

class KeychainSecretStore final : public SecretStore {
  public:
    QString read(const QString& key, QString* error = nullptr) const override;
    bool write(const QString& key, const QString& value, QString* error = nullptr) override;
    bool remove(const QString& key, QString* error = nullptr) override;
};
