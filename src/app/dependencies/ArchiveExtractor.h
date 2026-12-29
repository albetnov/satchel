#pragma once

#include <QDir>
#include <QString>
#include <QStringList>

class ArchiveExtractor final {
  public:
    static bool extract(const QString& archivePath, const QDir& destination,
                        QStringList& extractedFiles, QString& error,
                        QStringList* extractedDirectories = nullptr);
    static bool containsFileWithPrefix(const QString& archivePath, const QString& fileNamePrefix,
                                       QString& error);
};
