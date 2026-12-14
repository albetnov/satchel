#pragma once

#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <cstdint>
#include <optional>
#include <utility>

namespace FomodInstaller {

struct FileEntry {
    QString source;
    QString destination;
    bool hasDestination = false;
    bool destinationIsFolder = false;
    bool isFolder = false;
    int priority = 0;
};

struct Dependency {
    enum class Kind : std::uint8_t { File, Flag, Game, Composite };

    Kind kind = Kind::Composite;
    QString file;
    QString state;
    QString flag;
    QString value;
    QString op = QStringLiteral("And");
    QList<Dependency> children;
};

struct Plugin {
    QString name;
    QString description;
    QString image;
    QString typeName;
    QList<FileEntry> files;
    QList<std::pair<QString, QString>> conditionFlags;
    std::optional<Dependency> dependencies;
};

struct Group {
    QString name;
    QString type;
    QList<Plugin> plugins;
    std::optional<Dependency> visible;
};

struct Step {
    QString name;
    QList<Group> groups;
    std::optional<Dependency> visible;
};

struct Pattern {
    std::optional<Dependency> dependencies;
    QList<FileEntry> files;
};

struct Module {
    QString name;
    QString image;
    std::optional<Dependency> moduleDependencies;
    QList<FileEntry> requiredFiles;
    QList<Step> steps;
    QList<Pattern> patterns;
};

std::optional<Module> parse(const QString& xmlPath, QString* error);

QString pluginKey(int stepIndex, int groupIndex, int pluginIndex);
bool isUsable(const Plugin& plugin);
bool isLocked(const Group& group, const Plugin& plugin);
QSet<QString> defaultSelections(const Module& module);

// Evaluates a dependency tree. File dependencies are checked under gamePath;
// an empty gamePath treats file dependencies as met (game unknown while
// staging). Game-version dependencies are treated as met: Satchel cannot
// evaluate other games' versions. Unmet requirements are described in unmet.
bool evaluate(const Dependency& dependency, const QHash<QString, QString>& flags,
              const QString& gamePath, QStringList* unmet);

} // namespace FomodInstaller
