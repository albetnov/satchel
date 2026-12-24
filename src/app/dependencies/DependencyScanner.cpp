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
    if (exists("OptiScaler.asi"))
        optiscaler << "OptiScaler.asi";
    if (exists("winmm.dll") && exists("OptiScaler.ini"))
        optiscaler << "winmm.dll (legacy OptiScaler loader)";
    if (exists("plugins/OptiPatcher.asi"))
        optiscaler << "plugins/OptiPatcher.asi";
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
    QStringList dinput8Loader;
    if (exists("dinput8.dll"))
        dinput8Loader << "dinput8.dll";
    return {QDateTime::currentDateTime().toString(Qt::ISODate),
            optiscaler.contains("OptiScaler.ini") || optiscaler.contains("OptiScaler.asi"),
            optiscaler,
            lml.contains("lml/") && lml.contains("vfs.asi"),
            lml,
            scriptHook.contains("ScriptHookRDR2.dll"),
            scriptHook,
            dinput8Loader.contains("dinput8.dll"),
            dinput8Loader};
}
