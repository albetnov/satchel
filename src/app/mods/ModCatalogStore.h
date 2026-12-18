#pragma once

#include <QString>
#include <QVariantList>
#include <QVariantMap>

class ModCatalogStore final {
  public:
    struct State {
        QString scannedAt;
        QVariantList baseMods;
        QVariantList files;
        QVariantMap overrides;
        QVariantList importedMods;
        bool hasScan = false;
    };

    static State load(const QString& settingsFilePath, const QString& gamePath);
    static bool hasSavedScan(const QString& settingsFilePath, const QString& gamePath);
    static bool save(const QString& settingsFilePath, const QString& gamePath,
                     const QString& scannedAt, const QVariantList& baseMods,
                     const QVariantList& files, const QVariantMap& overrides,
                     const QVariantList& importedMods);
    static void applyImportedMetadata(QVariantList& baseMods, QVariantList& files,
                                      QVariantList& importedMods, const QString& gamePath = {});
    static QVariantList applyOverrides(const QVariantList& baseMods, const QVariantList& files,
                                       const QVariantMap& overrides);
};
