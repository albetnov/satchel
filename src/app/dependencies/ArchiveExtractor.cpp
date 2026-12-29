#include "ArchiveExtractor.h"

#include <archive.h>
#include <archive_entry.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace {
constexpr quint64 MaximumExpandedBytes = 2ULL * 1024 * 1024 * 1024;
constexpr qsizetype MaximumEntryCount = 20000;

QString archiveErrorMessage(archive* reader, const QString& fallback) {
    const char* message = archive_error_string(reader);
    return message ? QString::fromLocal8Bit(message) : fallback;
}

QString safeRelativePath(const char* rawPath) {
    QString path = QString::fromUtf8(rawPath).replace('\\', '/');
    if (path.startsWith('/') || (path.size() > 1 && path.at(1) == ':'))
        return {};
    if (path.split('/', Qt::SkipEmptyParts).contains(".."))
        return {};
    QString cleaned = QDir::cleanPath(path);
    if (cleaned == "." || cleaned == ".." || cleaned.startsWith("../"))
        return {};
    return cleaned;
}

bool extractFile(archive* reader, const QString& target, quint64& totalBytes) {
    QSaveFile output(target);
    if (!output.open(QIODevice::WriteOnly))
        return false;

    char buffer[64 * 1024];
    la_ssize_t count = 0;
    while ((count = archive_read_data(reader, buffer, sizeof(buffer))) > 0) {
        const auto bytes = static_cast<quint64>(count);
        if (totalBytes > MaximumExpandedBytes - bytes || output.write(buffer, count) != count)
            return false;
        totalBytes += bytes;
    }
    return count == 0 && output.commit();
}
} // namespace

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool ArchiveExtractor::containsFileWithPrefix(const QString& archivePath,
                                              const QString& fileNamePrefix, QString& error) {
    struct archive* reader = archive_read_new();
    archive_read_support_filter_all(reader);
    archive_read_support_format_all(reader);
    const QByteArray encodedPath = QFile::encodeName(archivePath);
    if (archive_read_open_filename(reader, encodedPath.constData(), 10240) != ARCHIVE_OK) {
        error = archiveErrorMessage(reader, QStringLiteral("Could not open the archive."));
        archive_read_free(reader);
        return false;
    }
    qsizetype entries = 0;
    archive_entry* entry = nullptr;
    int status = ARCHIVE_OK;
    while ((status = archive_read_next_header(reader, &entry)) == ARCHIVE_OK) {
        if (++entries > MaximumEntryCount) {
            error = "The archive contains too many entries to inspect safely.";
            archive_read_free(reader);
            return false;
        }
        const QString relative = safeRelativePath(archive_entry_pathname(entry));
        if (relative.isEmpty()) {
            error = "The archive contains an unsafe path or a link.";
            archive_read_free(reader);
            return false;
        }
        if (QFileInfo(relative).fileName().startsWith(fileNamePrefix)) {
            archive_read_free(reader);
            return true;
        }
    }
    if (status != ARCHIVE_EOF) {
        error = archiveErrorMessage(reader,
                                    QStringLiteral("The archive could not be read completely."));
        archive_read_free(reader);
        return false;
    }
    archive_read_free(reader);
    return false;
}

bool ArchiveExtractor::extract(const QString& archivePath, const QDir& destination,
                               QStringList& extractedFiles, QString& error,
                               QStringList* extractedDirectories) {
    struct archive* reader = archive_read_new();
    archive_read_support_filter_all(reader);
    archive_read_support_format_all(reader);
    const QByteArray encodedPath = QFile::encodeName(archivePath);
    if (archive_read_open_filename(reader, encodedPath.constData(), 10240) != ARCHIVE_OK) {
        error = archiveErrorMessage(reader, QStringLiteral("Could not open the archive."));
        archive_read_free(reader);
        return false;
    }

    qsizetype entries = 0;
    quint64 expandedBytes = 0;
    archive_entry* entry = nullptr;
    int status = ARCHIVE_OK;
    while ((status = archive_read_next_header(reader, &entry)) == ARCHIVE_OK) {
        if (++entries > MaximumEntryCount) {
            error = "The archive contains too many entries to install safely.";
            archive_read_free(reader);
            return false;
        }
        const QString relative = safeRelativePath(archive_entry_pathname(entry));
        const auto type = archive_entry_filetype(entry);
        if (relative.isEmpty() || (type != AE_IFREG && type != AE_IFDIR)) {
            error = "The archive contains an unsafe path or a link.";
            archive_read_free(reader);
            return false;
        }

        const QString target = destination.filePath(relative);
        if (type == AE_IFDIR) {
            if (!QDir().mkpath(target)) {
                error = "Could not prepare the extracted files.";
                archive_read_free(reader);
                return false;
            }
            if (extractedDirectories && !relative.isEmpty())
                extractedDirectories->append(relative);
            continue;
        }
        if (!QDir().mkpath(QFileInfo(target).absolutePath()) ||
            !extractFile(reader, target, expandedBytes)) {
            error = "Could not extract the archive. It may be damaged or exceed the 2 GiB "
                    "expanded-size limit.";
            archive_read_free(reader);
            return false;
        }
        extractedFiles.append(relative);
    }
    if (status != ARCHIVE_EOF) {
        error = archiveErrorMessage(reader,
                                    QStringLiteral("The archive could not be read completely."));
        archive_read_free(reader);
        return false;
    }
    archive_read_free(reader);
    return true;
}
