#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>

namespace LmlCatalog {

struct Entry {
    QString folder;
    QString state = QStringLiteral("unknown");
    QString hint;
    bool canToggle = false;
};

struct Catalog {
    bool readable = false;
    QString errorHint;
    QVector<Entry> entries;

    std::optional<Entry> entryForFolder(const QString& folder) const;
    QVector<Entry> missingEntries(const QStringList& presentFolders) const;
};

Catalog read(const QString& gamePath);

} // namespace LmlCatalog
