#include "ModCatalogStore.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QSettings>
#include <algorithm>
#include <utility>

namespace {
QVariantMap readJsonMap(const QVariant& value) {
    const auto doc = QJsonDocument::fromJson(value.toString().toUtf8());
    return doc.object().toVariantMap();
}

void refreshMixedAggregate(QVariantMap& mod) {
    const QVariantList components = mod.value("components").toList();
    bool allEnabled = !components.isEmpty();
    bool allDisabled = !components.isEmpty();
    bool anyEnabled = false;
    bool anyDisabled = false;
    QStringList paths;
    for (const QVariant& item : components) {
        const QVariantMap component = item.toMap();
        const QString state = component.value("state").toString();
        allEnabled &= state == "enabled";
        allDisabled &= state == "disabled";
        anyEnabled |= state == "enabled";
        anyDisabled |= state == "disabled";
        paths.append(component.value("type").toString() + " · " +
                     component.value("path").toString());
    }
    mod.insert("type", QStringLiteral("Mixed"));
    mod.insert("enabled", allEnabled);
    mod.insert("state", allEnabled    ? QStringLiteral("enabled")
                        : allDisabled ? QStringLiteral("disabled")
                                      : QStringLiteral("mixed"));
    mod.insert("path", paths.join(QStringLiteral("  |  ")));
    mod.insert("hasEnabledComponent", anyEnabled);
    mod.insert("hasDisabledComponent", anyDisabled);
    mod.insert("canToggle", false);
}
} // namespace

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
ModCatalogStore::State ModCatalogStore::load(const QString& settingsFilePath,
                                             const QString& gamePath) {
    State state;
    QSettings settings(settingsFilePath, QSettings::IniFormat);
    if (settings.value("Mods/gamePath").toString() != gamePath)
        return state;
    const QVariantMap cache = readJsonMap(settings.value("Mods/cache"));
    state.overrides = readJsonMap(settings.value("Mods/overrides"));
    const auto imported =
        QJsonDocument::fromJson(settings.value("Mods/imported").toString().toUtf8());
    state.importedMods = imported.array().toVariantList();
    if (cache.value("scanVersion").toInt() == 3) {
        state.scannedAt = cache.value("scannedAt").toString();
        state.baseMods = cache.value("mods").toList();
        state.files = cache.value("files").toList();
        state.hasScan = true;
    }
    return state;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool ModCatalogStore::hasSavedScan(const QString& settingsFilePath, const QString& gamePath) {
    QSettings settings(settingsFilePath, QSettings::IniFormat);
    const QVariantMap cache = readJsonMap(settings.value("Mods/cache"));
    return settings.value("Mods/gamePath").toString() == gamePath &&
           cache.value("scanVersion").toInt() == 3 && cache.contains("scannedAt") &&
           cache.contains("mods") && cache.contains("files");
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool ModCatalogStore::save(const QString& settingsFilePath, const QString& gamePath,
                           const QString& scannedAt, const QVariantList& baseMods,
                           const QVariantList& files, const QVariantMap& overrides,
                           const QVariantList& importedMods) {
    QSettings settings(settingsFilePath, QSettings::IniFormat);
    const QVariantMap cache{
        {"scanVersion", 3}, {"scannedAt", scannedAt}, {"mods", baseMods}, {"files", files}};
    settings.setValue("Mods/gamePath", gamePath);
    settings.setValue("Mods/cache", QString::fromUtf8(QJsonDocument::fromVariant(cache).toJson(
                                        QJsonDocument::Compact)));
    settings.setValue(
        "Mods/overrides",
        QString::fromUtf8(QJsonDocument::fromVariant(overrides).toJson(QJsonDocument::Compact)));
    settings.setValue(
        "Mods/imported",
        QString::fromUtf8(QJsonDocument::fromVariant(importedMods).toJson(QJsonDocument::Compact)));
    settings.sync();
    return settings.status() == QSettings::NoError;
}

void ModCatalogStore::applyImportedMetadata(QVariantList& baseMods, QVariantList& files,
                                            const QVariantList& importedMods) {

    for (const QVariant& importedValue : std::as_const(importedMods)) {
        QVariantMap imported = importedValue.toMap();
        imported.insert("imported", true);
        const QString key = imported.value("key").toString();
        const QVariantList importedComponents = imported.value("components").toList();
        if (!importedComponents.isEmpty()) {
            QSet<QString> componentKeys;
            for (const QVariant& component : importedComponents)
                componentKeys.insert(component.toMap().value("key").toString());

            for (auto it = baseMods.begin(); it != baseMods.end();) {
                const QVariantMap base = it->toMap();
                bool overlaps = base.value("key").toString() == key;
                for (const QVariant& component : base.value("components").toList())
                    overlaps |= componentKeys.contains(component.toMap().value("key").toString());
                if (!overlaps) {
                    ++it;
                    continue;
                }

                QVariantMap currentByKey;
                for (const QVariant& component : base.value("components").toList()) {
                    const QVariantMap part = component.toMap();
                    currentByKey.insert(part.value("key").toString(), part);
                }
                QVariantList mergedComponents;
                for (const QVariant& component : importedComponents) {
                    QVariantMap part = component.toMap();
                    const QVariantMap current =
                        currentByKey.value(part.value("key").toString()).toMap();
                    if (!current.isEmpty()) {
                        part.insert("path", current.value("path"));
                        part.insert("enabled", current.value("enabled"));
                        part.insert("state", current.value("state"));
                        part.insert("canToggle", current.value("canToggle"));
                        part.insert("toggleHint", current.value("toggleHint"));
                    }
                    mergedComponents.append(part);
                }
                imported.insert("components", mergedComponents);
                if (mergedComponents.size() == 1) {
                    const QVariantMap component = mergedComponents.constFirst().toMap();
                    for (const QString& field :
                         {QStringLiteral("path"), QStringLiteral("enabled"),
                          QStringLiteral("state"), QStringLiteral("canToggle"),
                          QStringLiteral("toggleHint")})
                        imported.insert(field, component.value(field));
                }
                it = baseMods.erase(it);
            }
            baseMods.append(imported);
            if (importedComponents.size() > 1) {
                refreshMixedAggregate(imported);
                baseMods.last() = imported;
            }
        } else {
            bool replaced = false;
            for (QVariant& value : baseMods) {
                if (value.toMap().value("key").toString() == key) {
                    value = imported;
                    replaced = true;
                    break;
                }
            }
            if (!replaced)
                baseMods.append(imported);
        }
        for (const QVariant& member : imported.value("members").toList()) {
            const QString path = member.toString();
            const QString kind = QFileInfo(path).suffix().toCaseFolded();
            if (kind != "ini" && kind != "log")
                continue;
            const bool found =
                std::any_of(files.cbegin(), files.cend(), [&path](const QVariant& f) {
                    return f.toMap().value("path").toString() == path;
                });
            if (!found)
                files.append(QVariantMap{{"path", path}, {"kind", kind}});
        }
    }
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QVariantList ModCatalogStore::applyOverrides(const QVariantList& baseMods,
                                             const QVariantList& files,
                                             const QVariantMap& overrides) {
    QVariantList mods = baseMods;
    QSet<QString> availableFiles;
    for (const QVariant& candidate : std::as_const(files))
        availableFiles.insert(candidate.toMap().value("path").toString());
    for (QVariant& modValue : mods) {
        QVariantMap mod = modValue.toMap();
        if (mod.value("components").toList().isEmpty() &&
            (mod.value("type").toString() == "ASI" || mod.value("type").toString() == "LML")) {
            mod.insert("components",
                       QVariantList{QVariantMap{{"key", mod.value("key")},
                                                {"type", mod.value("type")},
                                                {"path", mod.value("path")},
                                                {"enabled", mod.value("enabled")},
                                                {"state", mod.value("state")},
                                                {"canToggle", mod.value("canToggle")},
                                                {"toggleHint", mod.value("toggleHint")}}});
        }
        const QVariantMap override = overrides.value(mod.value("key").toString()).toMap();
        const QString customName = override.value("name").toString().trimmed();
        mod.insert("customName", !customName.isEmpty());
        if (!customName.isEmpty())
            mod.insert("name", customName);
        if (override.contains("nexus")) {
            const QVariantMap nexus = override.value("nexus").toMap();
            if (nexus.isEmpty())
                mod.remove("nexus");
            else
                mod.insert("nexus", nexus);
        }
        for (const QString& kind : {QStringLiteral("ini"), QStringLiteral("log")}) {
            const QString chosen = override.value(kind).toString();
            if (!chosen.isEmpty() && availableFiles.contains(chosen)) {
                mod.insert(kind + "Path", chosen);
                mod.insert(kind + "Source", "manual");
            } else {
                const QString path = mod.value(kind + "Path").toString();
                int matchingMembers = 0;
                bool pathInPackage = false;
                for (const QVariant& member : mod.value("members").toList()) {
                    const QString memberPath = member.toString();
                    if (QFileInfo(memberPath).suffix().compare(kind, Qt::CaseInsensitive) == 0) {
                        ++matchingMembers;
                        pathInPackage |= memberPath == path;
                    }
                }
                mod.insert(kind + "Source",
                           path.isEmpty() ? QString{}
                           : mod.value("imported").toBool() && matchingMembers == 1 && pathInPackage
                               ? QStringLiteral("package")
                               : QStringLiteral("inferred"));
            }
            mod.insert(kind, !mod.value(kind + "Path").toString().isEmpty());
        }
        modValue = mod;
    }

    return mods;
}
