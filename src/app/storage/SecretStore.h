#pragma once

#include <QString>

// Small synchronous abstraction over the OS credential store. Implementations
// must never fall back to plaintext storage when the secure backend is absent.
class SecretStore {
  public:
    virtual ~SecretStore() = default;

    // Returns an empty string when the key is absent. Sets error only when the
    // store itself could not be read.
    virtual QString read(const QString& key, QString* error = nullptr) const = 0;
    virtual bool write(const QString& key, const QString& value, QString* error = nullptr) = 0;
    virtual bool remove(const QString& key, QString* error = nullptr) = 0;
};

namespace SecretKeys {
inline QString nexusApiKey() { return QStringLiteral("nexus-api-key"); }
} // namespace SecretKeys

SecretStore& defaultSecretStore();
