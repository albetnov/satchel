#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QVariant>
#include <QVariantMap>

namespace NexusSaveMetadata {
inline bool isSaveGameTag(const QString& id, const QString& name) {
    return id == QStringLiteral("1040") ||
           name.compare(QStringLiteral("Saved games"), Qt::CaseInsensitive) == 0;
}

inline bool hasSaveGameTag(const QJsonObject& modData) {
    for (const QJsonValue& value : modData.value(QStringLiteral("tags")).toArray()) {
        if (!value.isObject())
            continue;
        const QJsonObject tag = value.toObject();
        if (isSaveGameTag(tag.value(QStringLiteral("id")).toString(),
                          tag.value(QStringLiteral("name")).toString()))
            return true;
    }
    return false;
}

inline bool hasSaveGameTag(const QVariantMap& detail) {
    for (const QVariant& value : detail.value(QStringLiteral("tags")).toList()) {
        if (value.toString().compare(QStringLiteral("Saved games"), Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}
} // namespace NexusSaveMetadata
