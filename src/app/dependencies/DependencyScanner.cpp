#include "DependencyScanner.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>

QString DependencyScanner::dinput8LoaderFile(const QString& gamePath) {
    const QDir gameDir(QDir::fromNativeSeparators(gamePath.trimmed()));
    const QStringList entries = gameDir.entryList(QDir::Files);
    for (const QString& entry : entries) {
        if (entry.compare(QStringLiteral("dinput8.dll"), Qt::CaseInsensitive) == 0)
            return entry;
    }
    return {};
}

bool DependencyScanner::hasDinput8Loader(const QString& gamePath) {
    return !dinput8LoaderFile(gamePath).isEmpty();
}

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
    const QString loaderFile = dinput8LoaderFile(gamePath);
    if (!loaderFile.isEmpty())
        dinput8Loader << loaderFile;
    return {QDateTime::currentDateTime().toString(Qt::ISODate),
            optiscaler.contains("OptiScaler.ini") || optiscaler.contains("OptiScaler.asi"),
            optiscaler,
            lml.contains("lml/") && lml.contains("vfs.asi"),
            lml,
            scriptHook.contains("ScriptHookRDR2.dll"),
            scriptHook,
            !loaderFile.isEmpty(),
            dinput8Loader};
}
