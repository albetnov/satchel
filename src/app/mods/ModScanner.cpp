#include "ModScanner.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFileInfoList>
#include <QMap>
#include <QVariantList>

namespace {
QString displayName(QString name) {
    name.replace('_', ' ');
    name.replace('-', ' ');
    return name;
}

QString normalizedRelativePath(const QString& path) { return QDir::fromNativeSeparators(path); }

QVariantMap makeMod(const QString& type, const QString& relativePath, const QString& stem,
                    const QMap<QString, QString>& configByStem,
                    const QMap<QString, QString>& logByStem) {
    const QString foldedStem = stem.toCaseFolded();
    const QString key = type + ':' + normalizedRelativePath(relativePath).toCaseFolded();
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
} // namespace

QVariantMap ModScanner::scan(const QString& gamePath) {
    const QDir root(QDir::fromNativeSeparators(gamePath.trimmed()));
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
        if (file.isSymLink() || file.suffix().compare("asi", Qt::CaseInsensitive) != 0 ||
            file.fileName().compare("vfs.asi", Qt::CaseInsensitive) == 0)
            continue;
        mods.append(
            makeMod("ASI", file.fileName(), file.completeBaseName(), configsByStem, logsByStem));
    }

    const QDir lmlDir(root.filePath("lml"));
    const QFileInfoList lmlFolders =
        lmlDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo& folder : lmlFolders) {
        if (folder.isSymLink())
            continue;
        const QString relativePath = QStringLiteral("lml/") + folder.fileName();
        mods.append(makeMod("LML", relativePath, folder.fileName(), configsByStem, logsByStem));
    }

    return {{"scannedAt", QDateTime::currentDateTime().toString(Qt::ISODate)},
            {"mods", mods},
            {"files", candidates}};
}
