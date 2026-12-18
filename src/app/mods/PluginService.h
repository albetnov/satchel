#pragma once

#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class PluginService final {
  public:
    struct ApplyResult {
        bool success = false;
        bool changed = false;
        QString error;
    };

    static bool isPlugin(const QVariantMap& mod);
    static QString targetRoot(const QVariantMap& mod);
    static QStringList targetFiles(const QString& gamePath, const QVariantMap& mod);
    static bool appliedToTarget(const QVariantMap& plugin, const QString& targetKey);
    static QStringList appliedTargetKeys(const QVariantMap& plugin);

    static bool setTargets(QVariantMap& plugin, const QStringList& targetKeys,
                           const QVariantList& mods);
    static bool addMapping(QVariantMap& plugin, const QString& source, const QString& destination);
    static bool updateMapping(QVariantMap& plugin, int index, const QString& destination);
    static bool removeMapping(QVariantMap& plugin, int index);

    static ApplyResult apply(QVariantMap& plugin, const QVariantList& mods,
                             const QString& gamePath);
    static ApplyResult revertTarget(QVariantMap& plugin, const QVariantList& mods,
                                    const QString& gamePath, const QString& targetKey);

    static bool mergeUpdatedPlugin(const QVariantMap& existing, QVariantMap& incoming,
                                   QString& error);
};
