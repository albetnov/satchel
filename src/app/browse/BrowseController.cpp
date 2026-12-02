#include "BrowseController.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QUrl>
#include <algorithm>

namespace {
constexpr qint64 kMaximumTextBytes = 1024LL * 1024;

QString localPath(const QString& value) {
    const QString trimmed = value.trimmed();
    if (trimmed.isEmpty())
        return {};

    QString path = trimmed;
    if (trimmed.startsWith(QStringLiteral("file:"), Qt::CaseInsensitive)) {
        const QUrl url(trimmed);
        if (!url.isLocalFile())
            return {};
        path = url.toLocalFile();
    }
    if (!QDir::isAbsolutePath(path))
        return {};
    return QDir::cleanPath(QDir::fromNativeSeparators(path));
}

bool isArchive(const QString& name) {
    const QString lower = name.toLower();
    return lower.endsWith(QStringLiteral(".zip")) || lower.endsWith(QStringLiteral(".7z")) ||
           lower.endsWith(QStringLiteral(".rar"));
}

bool isTextExtension(const QString& name) {
    const QString lower = name.toLower();
    return lower.endsWith(QStringLiteral(".md")) || lower.endsWith(QStringLiteral(".txt"));
}
} // namespace

BrowseController::BrowseController(QObject* parent) : QObject(parent) {}

QString BrowseController::homePath() const { return QDir::homePath(); }

QVariantList BrowseController::entries(const QString& path) const {
    const QString normalized = localPath(path);
    const QFileInfo directoryInfo(normalized);
    if (normalized.isEmpty() || directoryInfo.isSymLink() || !directoryInfo.isDir())
        return {};

    QDir directory(normalized);
    const QFileInfoList items = directory.entryInfoList(
        QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
        QDir::NoSort);
    QList<QFileInfo> visibleItems;
    visibleItems.reserve(items.size());
    for (const QFileInfo& item : items) {
        // Do not expose symlinks in the in-app browser. This prevents navigation
        // through linked directories and keeps the browser rooted in real paths.
        if (!item.isSymLink())
            visibleItems.append(item);
    }
    std::sort(visibleItems.begin(), visibleItems.end(),
              [](const QFileInfo& left, const QFileInfo& right) {
                  if (left.isDir() != right.isDir())
                      return left.isDir();
                  const int comparison =
                      QString::compare(left.fileName(), right.fileName(), Qt::CaseInsensitive);
                  return comparison == 0 ? left.fileName() < right.fileName() : comparison < 0;
              });

    QVariantList result;
    result.reserve(visibleItems.size());
    for (const QFileInfo& item : visibleItems) {
        result.append(
            QVariantMap{{QStringLiteral("name"), item.fileName()},
                        {QStringLiteral("path"), item.absoluteFilePath()},
                        {QStringLiteral("isDirectory"), item.isDir()},
                        {QStringLiteral("isArchive"), !item.isDir() && isArchive(item.fileName())},
                        {QStringLiteral("size"), item.isFile() ? item.size() : 0}});
    }
    return result;
}

QString BrowseController::parentPath(const QString& path) const {
    const QString normalized = localPath(path);
    if (normalized.isEmpty())
        return {};
    const QFileInfo info(normalized);
    if (info.isSymLink() || !info.isDir())
        return {};
    const QString parent = QDir(normalized).absolutePath();
    const QString up = QDir(parent).absoluteFilePath(QStringLiteral(".."));
    const QString cleanedUp = QDir::cleanPath(up);
    return cleanedUp == QDir::cleanPath(parent) ? QString{} : cleanedUp;
}

bool BrowseController::isDirectory(const QString& path) const {
    const QString normalized = localPath(path);
    if (normalized.isEmpty())
        return false;
    const QFileInfo info(normalized);
    return info.exists() && info.isDir() && !info.isSymLink();
}

QVariantMap BrowseController::readTextFile(const QString& path) const {
    const QString normalized = localPath(path);
    if (normalized.isEmpty() || !isTextExtension(QFileInfo(normalized).fileName()))
        return {{QStringLiteral("error"), QStringLiteral("Choose a local .md or .txt file.")}};

    const QFileInfo info(normalized);
    if (!info.exists() || !info.isFile() || info.isSymLink())
        return {{QStringLiteral("error"),
                 QStringLiteral("This document is missing or unsafe to read.")}};
    if (info.size() > kMaximumTextBytes)
        return {{QStringLiteral("error"),
                 QStringLiteral("This document is larger than the 1 MiB preview limit.")}};

    QFile file(normalized);
    if (!file.open(QIODevice::ReadOnly))
        return {{QStringLiteral("error"), QStringLiteral("Could not read this document.")}};
    const QByteArray contents = file.read(kMaximumTextBytes + 1);
    if (contents.size() > kMaximumTextBytes)
        return {{QStringLiteral("error"),
                 QStringLiteral("This document is larger than the 1 MiB preview limit.")}};
    if (contents.contains('\0'))
        return {{QStringLiteral("error"), QStringLiteral("This document is not plain text.")}};
    return {{QStringLiteral("error"), QString{}},
            {QStringLiteral("content"), QString::fromUtf8(contents)}};
}
