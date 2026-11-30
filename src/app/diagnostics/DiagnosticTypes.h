#pragma once

#include "../conflicts/ConflictScanTypes.h"
#include <QDateTime>
#include <QStringList>

namespace diagnostics {
struct Context {
    QString gamePath;
    QStringList lmlLogs;
    QStringList protonLogs;
    QStringList protonCrashFiles;
    QStringList crashFiles;
    QString protonLogDir;
    QString protonCrashDir;
};
struct Artifact {
    QString id;
    QString path;
    QString type;
    qint64 size = 0;
    QDateTime modified;
    QString format;
};
struct Event {
    QString id;
    QString category;
    QString severity;
    QString collector;
    QString rawMessage;
    QString artifactId;
    int line = 0;
    QString resourceId;
    QString moduleName;
};
struct Finding {
    QString id;
    QString category;
    QString severity;
    QString strength;
    QString title;
    QString description;
    QStringList mods;
    QStringList resources;
    QStringList evidenceIds;
    QString expectedWinner;
    QString action;
    QString evidenceExcerpt;
};
struct TraceExcerpt {
    QString source;
    int firstLine = 0;
    QString text;
};
struct ScriptHookIncident {
    QString artifactId;
    QString moduleName;
    QString exceptionType;
    QString excerpt;
    int firstLine = 0;
    int lastLine = 0;
};
struct Session {
    QString id;
    QString platform;
    QString gamePath;
    QDateTime generatedAt;
    conflicts::ScanResult snapshot;
    QList<Artifact> artifacts;
    QList<Event> events;
    QList<Finding> findings;
    QList<TraceExcerpt> traceExcerpts;
    QStringList warnings;
};
} // namespace diagnostics
