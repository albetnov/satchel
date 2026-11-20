#include "ModScanner.h"

#include <QDateTime>
#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QFileInfoList>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QVariantList>

namespace {
QString displayName(QString name) {
    name.replace('_', ' ');
    name.replace('-', ' ');
    return name;
}

QString normalizedRelativePath(const QString& path) { return QDir::fromNativeSeparators(path); }

struct LmlEntryState {
    QString state = QStringLiteral("unknown");
    QString hint;
    bool canToggle = false;
};

struct LmlCatalog {
    bool readable = false;
    QString errorHint;
    QHash<QString, LmlEntryState> entries;
};

QString lmlFolderKey(const QString& folder) {
    QString normalized = QDir::fromNativeSeparators(folder.trimmed());
    while (normalized.startsWith(QStringLiteral("./")))
        normalized.remove(0, 2);
    return QFileInfo(normalized).fileName().toCaseFolded();
}

LmlCatalog readLmlCatalog(const QString& gamePath) {
    LmlCatalog catalog;
    const QFileInfo lmlInfo(QDir(gamePath).filePath(QStringLiteral("lml")));
    if (lmlInfo.isSymLink()) {
        catalog.errorHint = QStringLiteral("The lml folder is a symbolic link.");
        return catalog;
    }
    const QString path = QDir(gamePath).filePath(QStringLiteral("lml/mods.xml"));
    if (QFileInfo(path).isSymLink()) {
        catalog.errorHint = QStringLiteral("lml/mods.xml is a symbolic link.");
        return catalog;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        catalog.errorHint = QFileInfo::exists(path) ? QStringLiteral("Could not read lml/mods.xml.")
                                                    : QStringLiteral("lml/mods.xml is missing.");
        return catalog;
    }

    QDomDocument document;
    const QDomDocument::ParseResult parseResult =
        document.setContent(&file, QDomDocument::ParseOption::PreserveSpacingOnlyNodes);
    if (!parseResult) {
        catalog.errorHint = QStringLiteral("Could not parse lml/mods.xml.");
        return catalog;
    }
    catalog.readable = true;

    const QDomNodeList nodes = document.elementsByTagName(QStringLiteral("Mod"));
    for (int index = 0; index < nodes.size(); ++index) {
        const QDomElement modElement = nodes.at(index).toElement();
        const QString folderKey = lmlFolderKey(modElement.attribute(QStringLiteral("folder")));
        if (folderKey.isEmpty())
            continue;

        LmlEntryState entry;
        const QDomElement enabledElement = modElement.firstChildElement(QStringLiteral("Enabled"));
        const QString enabledValue = enabledElement.text().trimmed().toCaseFolded();
        if (!enabledElement.isNull() && (enabledValue == "true" || enabledValue == "false")) {
            entry.state =
                enabledValue == "true" ? QStringLiteral("enabled") : QStringLiteral("disabled");
            entry.canToggle = true;
        } else {
            entry.hint = QStringLiteral("The LML entry has no readable enabled state.");
        }

        if (catalog.entries.contains(folderKey)) {
            entry.state = QStringLiteral("unknown");
            entry.hint = QStringLiteral("Duplicate entries exist in lml/mods.xml.");
            entry.canToggle = false;
            catalog.entries.insert(folderKey, entry);
        } else {
            catalog.entries.insert(folderKey, entry);
        }
    }
    return catalog;
}

QVariantMap makeMod(const QString& type, const QString& relativePath, const QString& stem,
                    const QMap<QString, QString>& configByStem,
                    const QMap<QString, QString>& logByStem, const QString& identityPath = {}) {
    const QString foldedStem = stem.toCaseFolded();
    const QString keyPath = identityPath.isEmpty() ? relativePath : identityPath;
    const QString key = type + ':' + normalizedRelativePath(keyPath).toCaseFolded();
    const QString iniPath = configByStem.value(foldedStem);
    const QString logPath = logByStem.value(foldedStem);
    return {{"key", key},
            {"name", displayName(stem)},
            {"stem", stem},
            {"type", type},
            {"path", normalizedRelativePath(relativePath)},
            {"iniPath", iniPath},
            {"logPath", logPath},
            {"ini", !iniPath.isEmpty()},
            {"log", !logPath.isEmpty()},
            {"iniInferred", !iniPath.isEmpty()},
            {"logInferred", !logPath.isEmpty()}};
}

QVariantMap componentFromMod(const QVariantMap& mod) {
    return {{"key", mod.value("key")},
            {"type", mod.value("type")},
            {"path", mod.value("path")},
            {"enabled", mod.value("enabled")},
            {"state", mod.value("state")},
            {"canToggle", mod.value("canToggle")},
            {"toggleHint", mod.value("toggleHint")}};
}

QVariantMap groupMods(const QVariantMap& asi, const QVariantMap& lml) {
    const QVariantMap asiComponent = componentFromMod(asi);
    const QVariantMap lmlComponent = componentFromMod(lml);
    const bool bothEnabled =
        asi.value("state").toString() == "enabled" && lml.value("state").toString() == "enabled";
    const bool bothDisabled =
        asi.value("state").toString() == "disabled" && lml.value("state").toString() == "disabled";
    const QString state = bothEnabled    ? QStringLiteral("enabled")
                          : bothDisabled ? QStringLiteral("disabled")
                                         : QStringLiteral("mixed");
    const QString key = QStringLiteral("MIXED:") + asi.value("key").toString() + QLatin1Char('|') +
                        lml.value("key").toString();
    const QString name = asi.value("name").toString();
    const QString asiPath = asi.value("path").toString();
    const QString lmlPath = lml.value("path").toString();
    QVariantMap grouped = asi;
    grouped.insert("key", key);
    grouped.insert("name", name);
    grouped.insert("stem", asi.value("stem"));
    grouped.insert("type", QStringLiteral("Mixed"));
    grouped.insert("path", QStringLiteral("ASI · %1  |  LML · %2").arg(asiPath, lmlPath));
    grouped.insert("components", QVariantList{asiComponent, lmlComponent});
    grouped.insert("enabled", bothEnabled);
    grouped.insert("state", state);
    grouped.insert("canToggle", false);
    grouped.insert("toggleHint", QString{});
    grouped.insert("imported", false);
    return grouped;
}

QVariantList groupMatchingMods(const QVariantList& mods) {
    QHash<QString, QStringList> asiKeysByStem;
    QHash<QString, QStringList> lmlKeysByStem;
    QHash<QString, QVariantMap> modsByKey;
    for (const QVariant& value : mods) {
        const QVariantMap mod = value.toMap();
        const QString stem = mod.value("stem").toString().toCaseFolded();
        const QString key = mod.value("key").toString();
        modsByKey.insert(key, mod);
        if (mod.value("type").toString() == "ASI")
            asiKeysByStem[stem].append(key);
        else if (mod.value("type").toString() == "LML")
            lmlKeysByStem[stem].append(key);
    }

    QSet<QString> groupedKeys;
    QHash<QString, QVariantMap> groupedByKey;
    for (auto it = asiKeysByStem.cbegin(); it != asiKeysByStem.cend(); ++it) {
        const QStringList lmlKeys = lmlKeysByStem.value(it.key());
        if (it.value().size() != 1 || lmlKeys.size() != 1)
            continue;
        const QVariantMap asi = modsByKey.value(it.value().constFirst());
        const QVariantMap lml = modsByKey.value(lmlKeys.constFirst());
        const QVariantMap grouped = groupMods(asi, lml);
        groupedKeys.insert(asi.value("key").toString());
        groupedKeys.insert(lml.value("key").toString());
        groupedByKey.insert(asi.value("key").toString(), grouped);
    }

    QVariantList result;
    for (const QVariant& value : mods) {
        const QVariantMap mod = value.toMap();
        const QString key = mod.value("key").toString();
        if (!groupedKeys.contains(key)) {
            result.append(mod);
        } else if (groupedByKey.contains(key)) {
            result.append(groupedByKey.value(key));
        }
    }
    return result;
}
} // namespace

QVariantMap ModScanner::scan(const QString& gamePath) {
    const QDir root(QDir::fromNativeSeparators(gamePath.trimmed()));
    const LmlCatalog lmlCatalog = readLmlCatalog(root.path());
    QVariantList mods;
    QVariantList candidates;
    QMap<QString, QStringList> configCandidatesByStem;
    QMap<QString, QStringList> logCandidatesByStem;

    const QFileInfoList rootFiles =
        root.entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo& file : rootFiles) {
        if (file.isSymLink())
            continue;
        const QString suffix = file.suffix().toCaseFolded();
        if (suffix != "ini" && suffix != "log")
            continue;
        const QString relativePath = file.fileName();
        candidates.append(QVariantMap{{"path", relativePath}, {"kind", suffix}});
        const QString stem = file.completeBaseName().toCaseFolded();
        auto& matches = suffix == "ini" ? configCandidatesByStem : logCandidatesByStem;
        matches[stem].append(relativePath);
    }

    QMap<QString, QString> configsByStem;
    QMap<QString, QString> logsByStem;
    for (auto it = configCandidatesByStem.cbegin(); it != configCandidatesByStem.cend(); ++it) {
        if (it.value().size() == 1)
            configsByStem.insert(it.key(), it.value().constFirst());
    }
    for (auto it = logCandidatesByStem.cbegin(); it != logCandidatesByStem.cend(); ++it) {
        if (it.value().size() == 1)
            logsByStem.insert(it.key(), it.value().constFirst());
    }

    for (const QFileInfo& file : rootFiles) {
        if (file.isSymLink())
            continue;
        const QString fileName = file.fileName();
        const bool enabled = file.suffix().compare("asi", Qt::CaseInsensitive) == 0;
        const bool disabled =
            fileName.endsWith(QStringLiteral(".asi.disabled"), Qt::CaseInsensitive);
        if ((!enabled && !disabled) || fileName.compare("vfs.asi", Qt::CaseInsensitive) == 0 ||
            fileName.compare("vfs.asi.disabled", Qt::CaseInsensitive) == 0)
            continue;

        const QString activeName = disabled ? fileName.left(fileName.size() - 9) : fileName;
        const QString stem = QFileInfo(activeName).completeBaseName();
        QVariantMap mod = makeMod("ASI", fileName, stem, configsByStem, logsByStem, activeName);
        mod.insert("enabled", enabled);
        mod.insert("state", enabled ? QStringLiteral("enabled") : QStringLiteral("disabled"));
        mod.insert("canToggle", true);
        mod.insert("toggleHint", QString{});
        mod.insert("components", QVariantList{componentFromMod(mod)});
        mods.append(mod);
    }

    const QDir lmlDir(root.filePath("lml"));
    const QFileInfoList lmlFolders =
        lmlDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo& folder : lmlFolders) {
        if (folder.isSymLink())
            continue;
        const QString relativePath = QStringLiteral("lml/") + folder.fileName();
        const QString folderKey = folder.fileName().toCaseFolded();
        LmlEntryState entry;
        if (!lmlCatalog.readable) {
            entry.hint = lmlCatalog.errorHint;
        } else if (lmlCatalog.entries.contains(folderKey)) {
            entry = lmlCatalog.entries.value(folderKey);
        } else {
            entry.state = QStringLiteral("unlisted");
            entry.hint = QStringLiteral("No matching entry exists in lml/mods.xml.");
        }

        QVariantMap mod =
            makeMod("LML", relativePath, folder.fileName(), configsByStem, logsByStem);
        mod.insert("enabled", entry.state == "enabled");
        mod.insert("state", entry.state);
        mod.insert("canToggle", entry.canToggle);
        mod.insert("toggleHint", entry.hint);
        mod.insert("components", QVariantList{componentFromMod(mod)});
        mods.append(mod);
    }

    return {{"scannedAt", QDateTime::currentDateTime().toString(Qt::ISODate)},
            {"mods", groupMatchingMods(mods)},
            {"files", candidates}};
}
