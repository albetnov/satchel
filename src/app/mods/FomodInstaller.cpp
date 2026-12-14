#include "FomodInstaller.h"

#include <QDir>
#include <QDomDocument>
#include <QDomElement>
#include <QFile>
#include <QFileInfo>
#include <algorithm>

namespace {
QString normalizePath(const QString& path) {
    QString normalized = QDir::fromNativeSeparators(path.trimmed());
    while (normalized.startsWith(QStringLiteral("./")))
        normalized.remove(0, 2);
    return QDir::cleanPath(normalized);
}

QString attribute(const QDomElement& element, const QString& primary,
                  const QString& fallback = {}) {
    if (element.hasAttribute(primary))
        return element.attribute(primary);
    if (!fallback.isEmpty() && element.hasAttribute(fallback))
        return element.attribute(fallback);
    return {};
}

bool hasAttribute(const QDomElement& element, const QString& primary,
                  const QString& fallback = {}) {
    return element.hasAttribute(primary) || (!fallback.isEmpty() && element.hasAttribute(fallback));
}

QList<QDomElement> childElements(const QDomElement& parent, const QString& tag) {
    QList<QDomElement> result;
    for (QDomNode node = parent.firstChild(); !node.isNull(); node = node.nextSibling()) {
        const QDomElement element = node.toElement();
        if (!element.isNull() && (tag.isEmpty() || element.tagName() == tag))
            result.append(element);
    }
    return result;
}

std::optional<QDomElement> childElement(const QDomElement& parent, const QString& tag) {
    for (const QDomElement& element : childElements(parent, tag))
        return element;
    return std::nullopt;
}

QString childText(const QDomElement& parent, const QString& tag) {
    const auto element = childElement(parent, tag);
    return element ? element->text().trimmed() : QString{};
}

FomodInstaller::FileEntry parseFileEntry(const QDomElement& element) {
    FomodInstaller::FileEntry entry;
    entry.source =
        normalizePath(attribute(element, QStringLiteral("source"), QStringLiteral("source_path")));
    entry.hasDestination =
        hasAttribute(element, QStringLiteral("destination"), QStringLiteral("destination_path"));
    const QString rawDestination =
        attribute(element, QStringLiteral("destination"), QStringLiteral("destination_path"));
    entry.destinationIsFolder =
        rawDestination.endsWith(QLatin1Char('/')) || rawDestination.endsWith(QLatin1Char('\\'));
    entry.destination = normalizePath(rawDestination);
    entry.isFolder = element.tagName() == QStringLiteral("folder");
    bool priorityOk = false;
    entry.priority = attribute(element, QStringLiteral("priority")).toInt(&priorityOk);
    if (!priorityOk)
        entry.priority = 0;
    return entry;
}

QList<FomodInstaller::FileEntry> parseFiles(const QDomElement& parent) {
    QList<FomodInstaller::FileEntry> result;
    for (const QDomElement& element : childElements(parent, QString{})) {
        if (element.tagName() == QStringLiteral("file") ||
            element.tagName() == QStringLiteral("folder"))
            result.append(parseFileEntry(element));
    }
    return result;
}

FomodInstaller::Dependency parseDependencyElement(const QDomElement& element);

FomodInstaller::Dependency parseCompositeChildren(const QDomElement& parent) {
    FomodInstaller::Dependency result;
    result.kind = FomodInstaller::Dependency::Kind::Composite;
    result.op = parent.hasAttribute(QStringLiteral("operator"))
                    ? parent.attribute(QStringLiteral("operator"))
                    : QStringLiteral("And");
    for (const QDomElement& child : childElements(parent, QString{}))
        result.children.append(parseDependencyElement(child));
    return result;
}

FomodInstaller::Dependency parseDependencyElement(const QDomElement& element) {
    const QString tag = element.tagName();
    if (tag == QStringLiteral("fileDependency")) {
        FomodInstaller::Dependency dependency;
        dependency.kind = FomodInstaller::Dependency::Kind::File;
        dependency.file = normalizePath(element.attribute(QStringLiteral("file")));
        dependency.state = element.attribute(QStringLiteral("state"));
        return dependency;
    }
    if (tag == QStringLiteral("flagDependency")) {
        FomodInstaller::Dependency dependency;
        dependency.kind = FomodInstaller::Dependency::Kind::Flag;
        dependency.flag = element.attribute(QStringLiteral("flag"));
        dependency.value = element.attribute(QStringLiteral("value"));
        return dependency;
    }
    if (tag == QStringLiteral("gameDependency") || tag == QStringLiteral("fommDependency")) {
        FomodInstaller::Dependency dependency;
        dependency.kind = FomodInstaller::Dependency::Kind::Game;
        dependency.value = element.attribute(QStringLiteral("version"));
        return dependency;
    }
    return parseCompositeChildren(element);
}

std::optional<FomodInstaller::Dependency> parseDependencyContainer(const QDomElement& parent,
                                                                   const QString& tag) {
    const auto element = childElement(parent, tag);
    if (!element)
        return std::nullopt;
    return parseCompositeChildren(*element);
}

bool orderIsExplicit(const QDomElement& parent) {
    return parent.attribute(QStringLiteral("order"))
               .compare(QStringLiteral("Explicit"), Qt::CaseInsensitive) == 0;
}
} // namespace

namespace FomodInstaller {

std::optional<Module> parse(const QString& xmlPath, QString* error) {
    const QFileInfo info(xmlPath);
    if (!info.isFile() || info.size() > 16LL * 1024 * 1024) {
        if (error != nullptr)
            *error = QStringLiteral("The FOMOD configuration is missing or too large.");
        return std::nullopt;
    }
    QFile file(xmlPath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error != nullptr)
            *error = QStringLiteral("The FOMOD configuration could not be read.");
        return std::nullopt;
    }
    QDomDocument document;
    const auto parseResult = document.setContent(file.readAll());
    if (!parseResult) {
        if (error != nullptr)
            *error = QStringLiteral("The FOMOD configuration is not valid XML (%1).")
                         .arg(parseResult.errorMessage);
        return std::nullopt;
    }
    const QDomElement root = document.documentElement();
    if (root.isNull() || root.tagName() != QStringLiteral("config")) {
        if (error != nullptr)
            *error = QStringLiteral("The FOMOD configuration has no config element.");
        return std::nullopt;
    }

    Module module;
    module.name = childText(root, QStringLiteral("moduleName"));
    module.image = normalizePath(childText(root, QStringLiteral("moduleImage")));
    module.moduleDependencies =
        parseDependencyContainer(root, QStringLiteral("moduleDependencies"));

    if (const auto required = childElement(root, QStringLiteral("requiredInstallFiles")))
        module.requiredFiles = parseFiles(*required);

    if (const auto stepsElement = childElement(root, QStringLiteral("installSteps"))) {
        for (const QDomElement& stepElement :
             childElements(*stepsElement, QStringLiteral("installStep"))) {
            Step step;
            step.name = stepElement.attribute(QStringLiteral("name"));
            step.visible = parseDependencyContainer(stepElement, QStringLiteral("visible"));
            const auto groupsElement =
                childElement(stepElement, QStringLiteral("optionalFileGroups"));
            if (groupsElement) {
                for (const QDomElement& groupElement :
                     childElements(*groupsElement, QStringLiteral("group"))) {
                    Group group;
                    group.name = groupElement.attribute(QStringLiteral("name"));
                    group.type = groupElement.attribute(QStringLiteral("type"));
                    group.visible =
                        parseDependencyContainer(groupElement, QStringLiteral("visible"));
                    const auto pluginsElement =
                        childElement(groupElement, QStringLiteral("plugins"));
                    if (pluginsElement) {
                        for (const QDomElement& pluginElement :
                             childElements(*pluginsElement, QStringLiteral("plugin"))) {
                            Plugin plugin;
                            plugin.name = pluginElement.attribute(QStringLiteral("name"));
                            plugin.description =
                                childText(pluginElement, QStringLiteral("description"));
                            if (const auto image =
                                    childElement(pluginElement, QStringLiteral("image")))
                                plugin.image =
                                    normalizePath(attribute(*image, QStringLiteral("path")));
                            if (const auto typeDescriptor =
                                    childElement(pluginElement, QStringLiteral("typeDescriptor")))
                                plugin.typeName =
                                    childText(*typeDescriptor, QStringLiteral("type"));
                            if (const auto files =
                                    childElement(pluginElement, QStringLiteral("files")))
                                plugin.files = parseFiles(*files);
                            if (const auto conditionFlags =
                                    childElement(pluginElement, QStringLiteral("conditionFlags"))) {
                                for (const QDomElement& flag :
                                     childElements(*conditionFlags, QStringLiteral("flag")))
                                    plugin.conditionFlags.append(
                                        {flag.attribute(QStringLiteral("name")),
                                         flag.text().trimmed()});
                            }
                            plugin.dependencies = parseDependencyContainer(
                                pluginElement, QStringLiteral("dependencies"));
                            group.plugins.append(std::move(plugin));
                        }
                        if (!orderIsExplicit(*pluginsElement))
                            std::sort(group.plugins.begin(), group.plugins.end(),
                                      [](const Plugin& left, const Plugin& right) {
                                          return left.name.compare(right.name,
                                                                   Qt::CaseInsensitive) < 0;
                                      });
                    }
                    step.groups.append(std::move(group));
                }
                if (!orderIsExplicit(*groupsElement))
                    std::sort(step.groups.begin(), step.groups.end(),
                              [](const Group& left, const Group& right) {
                                  return left.name.compare(right.name, Qt::CaseInsensitive) < 0;
                              });
            }
            module.steps.append(std::move(step));
        }
        if (!orderIsExplicit(*stepsElement))
            std::sort(module.steps.begin(), module.steps.end(),
                      [](const Step& left, const Step& right) {
                          return left.name.compare(right.name, Qt::CaseInsensitive) < 0;
                      });
    }

    if (const auto conditionals = childElement(root, QStringLiteral("conditionalFileInstalls"))) {
        const auto patterns = childElement(*conditionals, QStringLiteral("patterns"));
        const QDomElement& patternParent = patterns ? *patterns : *conditionals;
        for (const QDomElement& patternElement :
             childElements(patternParent, QStringLiteral("pattern"))) {
            Pattern pattern;
            pattern.dependencies =
                parseDependencyContainer(patternElement, QStringLiteral("dependencies"));
            if (const auto files = childElement(patternElement, QStringLiteral("files")))
                pattern.files = parseFiles(*files);
            module.patterns.append(std::move(pattern));
        }
    }
    return module;
}

QString pluginKey(int stepIndex, int groupIndex, int pluginIndex) {
    return QStringLiteral("%1.%2.%3").arg(stepIndex).arg(groupIndex).arg(pluginIndex);
}

bool isUsable(const Plugin& plugin) {
    return plugin.typeName.compare(QStringLiteral("NotUsable"), Qt::CaseInsensitive) != 0;
}

bool isLocked(const Group& group, const Plugin& plugin) {
    return group.type.compare(QStringLiteral("SelectAll"), Qt::CaseInsensitive) == 0 ||
           plugin.typeName.compare(QStringLiteral("Required"), Qt::CaseInsensitive) == 0;
}

QSet<QString> defaultSelections(const Module& module) {
    QSet<QString> selected;
    for (qsizetype stepIndex = 0; stepIndex < module.steps.size(); ++stepIndex) {
        const Step& step = module.steps.at(stepIndex);
        for (qsizetype groupIndex = 0; groupIndex < step.groups.size(); ++groupIndex) {
            const Group& group = step.groups.at(groupIndex);
            const bool exactlyOne =
                group.type.compare(QStringLiteral("SelectExactlyOne"), Qt::CaseInsensitive) == 0;
            const bool atMostOne =
                group.type.compare(QStringLiteral("SelectAtMostOne"), Qt::CaseInsensitive) == 0;
            const bool selectAll =
                group.type.compare(QStringLiteral("SelectAll"), Qt::CaseInsensitive) == 0;
            qsizetype recommendedIndex = -1;
            for (qsizetype pluginIndex = 0; pluginIndex < group.plugins.size(); ++pluginIndex) {
                const Plugin& plugin = group.plugins.at(pluginIndex);
                if (!isUsable(plugin))
                    continue;
                const bool recommended = plugin.typeName.compare(QStringLiteral("Recommended"),
                                                                 Qt::CaseInsensitive) == 0;
                if (recommended && recommendedIndex < 0)
                    recommendedIndex = pluginIndex;
                if (isLocked(group, plugin) || (selectAll && isUsable(plugin)) ||
                    (!exactlyOne && !atMostOne && recommended))
                    selected.insert(pluginKey(static_cast<int>(stepIndex),
                                              static_cast<int>(groupIndex),
                                              static_cast<int>(pluginIndex)));
            }
            if ((exactlyOne || atMostOne) && recommendedIndex >= 0)
                selected.insert(pluginKey(static_cast<int>(stepIndex), static_cast<int>(groupIndex),
                                          static_cast<int>(recommendedIndex)));
            else if (exactlyOne && selected.isEmpty()) {
                for (qsizetype pluginIndex = 0; pluginIndex < group.plugins.size(); ++pluginIndex) {
                    if (isUsable(group.plugins.at(pluginIndex))) {
                        selected.insert(pluginKey(static_cast<int>(stepIndex),
                                                  static_cast<int>(groupIndex),
                                                  static_cast<int>(pluginIndex)));
                        break;
                    }
                }
            }
        }
    }
    return selected;
}

bool evaluate(const Dependency& dependency, const QHash<QString, QString>& flags,
              const QString& gamePath, QStringList* unmet) {
    switch (dependency.kind) {
    case Dependency::Kind::Game:
        return true;
    case Dependency::Kind::File: {
        if (gamePath.isEmpty() || dependency.file.isEmpty())
            return true;
        const bool active =
            dependency.state.compare(QStringLiteral("Inactive"), Qt::CaseInsensitive) != 0;
        const bool exists = QFileInfo(QDir(gamePath).filePath(dependency.file)).exists();
        if (active == exists)
            return true;
        if (unmet != nullptr)
            unmet->append(
                active ? QStringLiteral("%1 (not found in the game folder)").arg(dependency.file)
                       : QStringLiteral("%1 (found in the game folder)").arg(dependency.file));
        return false;
    }
    case Dependency::Kind::Flag: {
        if (flags.value(dependency.flag) == dependency.value)
            return true;
        if (unmet != nullptr)
            unmet->append(QStringLiteral("%1 = %2").arg(dependency.flag, dependency.value));
        return false;
    }
    case Dependency::Kind::Composite: {
        const bool any = dependency.op.compare(QStringLiteral("Or"), Qt::CaseInsensitive) == 0;
        bool result = !any;
        QStringList childUnmet;
        for (const Dependency& child : dependency.children) {
            QStringList nested;
            const bool childMet = evaluate(child, flags, gamePath, &nested);
            if (any) {
                result = result || childMet;
                if (!childMet)
                    childUnmet.append(nested);
            } else {
                result = result && childMet;
                childUnmet.append(nested);
            }
        }
        if (!result && unmet != nullptr) {
            if (any && !childUnmet.isEmpty())
                unmet->append(
                    QStringLiteral("one of: %1").arg(childUnmet.join(QStringLiteral(" / "))));
            else
                unmet->append(childUnmet);
        }
        return result;
    }
    }
    return true;
}

} // namespace FomodInstaller
