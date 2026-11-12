#include "DependencyScanner.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>

DependencyScanResult DependencyScanner::scan(const QString& gamePath) {
    const QDir gameDir(QDir::fromNativeSeparators(gamePath.trimmed()));
    const auto exists = [&gameDir](const QString& relative) {
        return QFileInfo::exists(gameDir.filePath(relative));
    };
    QStringList optiscaler;
    if (exists("OptiScaler.ini"))
        optiscaler << "OptiScaler.ini";
    QStringList lml;
    if (QFileInfo(gameDir.filePath("lml")).isDir())
        lml << "lml/";
    if (exists("vfs.asi"))
        lml << "vfs.asi";
    if (exists("lml.ini"))
        lml << "lml.ini";
    QStringList scriptHook;
    if (exists("ScriptHookRDR2.dll"))
        scriptHook << "ScriptHookRDR2.dll";
    if (exists("ScriptHookConfig.ini"))
        scriptHook << "ScriptHookConfig.ini";
    return {QDateTime::currentDateTime().toString(Qt::ISODate),
            optiscaler.contains("OptiScaler.ini"),
            optiscaler,
            lml.contains("lml/") && lml.contains("vfs.asi"),
            lml,
            scriptHook.contains("ScriptHookRDR2.dll"),
            scriptHook};
}
