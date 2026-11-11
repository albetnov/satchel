#pragma once

#include <QString>
#include <QStringList>

class ArchiveExtractor final {
  public:
    static bool extract(const QString& archivePath, const QString& destination,
                        QStringList& extractedFiles, QString& error);
};
