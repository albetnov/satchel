#pragma once

#include "../src/app/storage/SecretStore.h"

#include <QHash>

class FakeSecretStore final : public SecretStore {
  public:
    QString read(const QString& key, QString* error = nullptr) const override {
        if (error)
            error->clear();
        if (failReads) {
            if (error)
                *error = QStringLiteral("fake keychain read failure");
            return {};
        }
        return values.value(key);
    }

    bool write(const QString& key, const QString& value, QString* error = nullptr) override {
        if (error)
            error->clear();
        if (failWrites) {
            if (error)
                *error = QStringLiteral("fake keychain write failure");
            return false;
        }
        values.insert(key, value);
        return true;
    }

    bool remove(const QString& key, QString* error = nullptr) override {
        if (error)
            error->clear();
        if (failRemoves) {
            if (error)
                *error = QStringLiteral("fake keychain remove failure");
            return false;
        }
        values.remove(key);
        return true;
    }

    QHash<QString, QString> values;
    bool failReads = false;
    bool failWrites = false;
    bool failRemoves = false;
};
