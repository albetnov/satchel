#pragma once

#include <QDir>
#include <QString>
#include <QVariantMap>

namespace ModComponents {
inline QString directLmlType(const QString& path) {
    const QString normalized = QDir::fromNativeSeparators(path);
    if (normalized.startsWith(QStringLiteral("lml/replace/"), Qt::CaseInsensitive))
        return QStringLiteral("REPLACE");
    if (normalized.startsWith(QStringLiteral("lml/stream/"), Qt::CaseInsensitive))
        return QStringLiteral("STREAM");
    return {};
}

inline bool isDirectLmlType(const QString& type) {
    return type == QStringLiteral("REPLACE") || type == QStringLiteral("STREAM");
}

inline bool isDirectLmlPath(const QString& path) { return !directLmlType(path).isEmpty(); }

inline bool isToggleableType(const QString& type) {
    return type == QStringLiteral("ASI") || type == QStringLiteral("LML") || isDirectLmlType(type);
}

inline QVariantMap makeDirectLmlComponent(const QString& path, bool enabled = true,
                                          bool canToggle = true, const QString& hint = {}) {
    const QString normalized = QDir::fromNativeSeparators(path);
    const QString type = directLmlType(normalized);
    return {
        {QStringLiteral("key"), type + QLatin1Char(':') + normalized.toCaseFolded()},
        {QStringLiteral("type"), type},
        {QStringLiteral("path"), normalized},
        {QStringLiteral("enabled"), enabled},
        {QStringLiteral("state"), enabled ? QStringLiteral("enabled") : QStringLiteral("disabled")},
        {QStringLiteral("canToggle"), canToggle},
        {QStringLiteral("toggleHint"), hint}};
}
} // namespace ModComponents
