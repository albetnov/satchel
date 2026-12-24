#include "DependencyScanResult.h"

QVariantMap DependencyScanResult::toVariantMap() const {
    if (scannedAt.isEmpty())
        return {};
    return {{"scannedAt", scannedAt},
            {"optiscaler", optiscaler},
            {"optiscalerEvidence", optiscalerEvidence},
            {"lml", lml},
            {"lmlEvidence", lmlEvidence},
            {"scripthook", scripthook},
            {"scripthookEvidence", scripthookEvidence},
            {"dinput8Loader", dinput8Loader},
            {"dinput8LoaderEvidence", dinput8LoaderEvidence}};
}

DependencyScanResult DependencyScanResult::fromVariantMap(const QVariantMap& value) {
    DependencyScanResult result;
    result.scannedAt = value.value("scannedAt").toString();
    result.optiscaler = value.value("optiscaler").toBool();
    result.optiscalerEvidence = value.value("optiscalerEvidence").toStringList();
    result.lml = value.value("lml").toBool();
    result.lmlEvidence = value.value("lmlEvidence").toStringList();
    result.scripthook = value.value("scripthook").toBool();
    result.scripthookEvidence = value.value("scripthookEvidence").toStringList();
    result.dinput8Loader = value.value("dinput8Loader").toBool();
    result.dinput8LoaderEvidence = value.value("dinput8LoaderEvidence").toStringList();
    return result;
}
