#include "LmlCatalog.h"

#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QXmlStreamReader>

namespace {
constexpr qint64 MaxCatalogSize = 4LL * 1024 * 1024;

QString normalizedFolder(const QString& folder) {
    QString normalized = QDir::fromNativeSeparators(folder.trimmed());
    while (normalized.startsWith(QStringLiteral("./")))
        normalized.remove(0, 2);
    if (normalized.isEmpty() || QDir::isAbsolutePath(normalized) ||
        normalized.contains(QLatin1Char('\\')) ||
        (normalized.size() >= 2 && normalized.at(1) == QLatin1Char(':')))
        return {};
    const QStringList components = normalized.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (components.contains(QStringLiteral("..")))
        return {};
    return QFileInfo(normalized).fileName();
}

QString folderKey(const QString& folder) { return normalizedFolder(folder).toCaseFolded(); }
} // namespace

std::optional<LmlCatalog::Entry> LmlCatalog::Catalog::entryForFolder(const QString& folder) const {
    const QString key = folderKey(folder);
    for (const Entry& entry : entries) {
        if (folderKey(entry.folder) == key)
            return entry;
    }
    return std::nullopt;
}

QVector<LmlCatalog::Entry>
LmlCatalog::Catalog::missingEntries(const QStringList& presentFolders) const {
    QSet<QString> presentKeys;
    for (const QString& folder : presentFolders)
        presentKeys.insert(folderKey(folder));

    QVector<Entry> missing;
    for (const Entry& entry : entries) {
        if (!presentKeys.contains(folderKey(entry.folder)))
            missing.append(entry);
    }
    return missing;
}

LmlCatalog::Catalog LmlCatalog::read(const QString& gamePath) {
    Catalog catalog;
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
    const QByteArray xml = file.read(MaxCatalogSize + 1);
    if (xml.size() > MaxCatalogSize || file.error() != QFileDevice::NoError) {
        catalog.errorHint = QStringLiteral("lml/mods.xml is too large or could not be read.");
        return catalog;
    }
    QXmlStreamReader safeReader(xml);
    while (!safeReader.atEnd()) {
        if (safeReader.readNext() == QXmlStreamReader::DTD) {
            catalog.errorHint = QStringLiteral("DTD declarations are not allowed in lml/mods.xml.");
            return catalog;
        }
    }
    if (safeReader.hasError()) {
        catalog.errorHint = QStringLiteral("Could not parse lml/mods.xml.");
        return catalog;
    }

    QDomDocument document;
    const QDomDocument::ParseResult parseResult =
        document.setContent(xml, QDomDocument::ParseOption::PreserveSpacingOnlyNodes);
    if (!parseResult) {
        catalog.errorHint = QStringLiteral("Could not parse lml/mods.xml.");
        return catalog;
    }
    catalog.readable = true;

    QHash<QString, qsizetype> indexByFolder;
    const QDomNodeList nodes = document.elementsByTagName(QStringLiteral("Mod"));
    for (int index = 0; index < nodes.size(); ++index) {
        const QDomElement modElement = nodes.at(index).toElement();
        const QString folder = normalizedFolder(modElement.attribute(QStringLiteral("folder")));
        if (folder.isEmpty())
            continue;
        const QString key = folder.toCaseFolded();

        Entry entry;
        entry.folder = folder;
        const QDomElement enabledElement = modElement.firstChildElement(QStringLiteral("Enabled"));
        const QString enabledValue = enabledElement.text().trimmed().toCaseFolded();
        if (!enabledElement.isNull() && (enabledValue == "true" || enabledValue == "false")) {
            entry.state =
                enabledValue == "true" ? QStringLiteral("enabled") : QStringLiteral("disabled");
            entry.canToggle = true;
        } else {
            entry.hint = QStringLiteral("The LML entry has no readable enabled state.");
        }

        const auto existing = indexByFolder.constFind(key);
        if (existing != indexByFolder.cend()) {
            entry.state = QStringLiteral("unknown");
            entry.hint = QStringLiteral("Duplicate entries exist in lml/mods.xml.");
            entry.canToggle = false;
            catalog.entries[*existing] = entry;
        } else {
            indexByFolder.insert(key, catalog.entries.size());
            catalog.entries.append(entry);
        }
    }
    return catalog;
}
