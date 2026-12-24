#pragma once

#include <QString>
#include <QStringList>
#include <QVariantMap>

struct DependencyScanResult final {
    QString scannedAt;
    bool optiscaler = false;
    QStringList optiscalerEvidence;
    bool lml = false;
    QStringList lmlEvidence;
    bool scripthook = false;
    QStringList scripthookEvidence;
    bool dinput8Loader = false;
    QStringList dinput8LoaderEvidence;

    QVariantMap toVariantMap() const;
    static DependencyScanResult fromVariantMap(const QVariantMap& value);
};
