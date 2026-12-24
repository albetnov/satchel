#include "ModFileController.h"
#include "../ini/IniParser.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QSaveFile>
#include <QUrl>
#include <QtConcurrent/QtConcurrentRun>
#include <utility>

namespace {
constexpr qint64 MaximumLogBytes = 1024LL * 1024LL;
constexpr qint64 MaximumIniBytes = 2LL * 1024LL * 1024LL;

QString fileReadError(const QString& path, const QString& detail) {
    return QStringLiteral("Could not read %1: %2").arg(path, detail);
}

QString resolveFile(const QString& gamePath, const QString& relativePath, QString* error) {
    const QString normalizedRelative = QDir::fromNativeSeparators(relativePath);
    const QString cleanedRelative = QDir::fromNativeSeparators(QDir::cleanPath(normalizedRelative));
    if (gamePath.isEmpty() || QDir::isAbsolutePath(cleanedRelative) ||
        cleanedRelative != normalizedRelative || cleanedRelative == QStringLiteral("..") ||
        cleanedRelative.startsWith(QStringLiteral("../"))) {
        *error = QStringLiteral("The selected file path is invalid.");
        return {};
    }
    const QDir gameDir(QDir::cleanPath(QDir::fromNativeSeparators(gamePath)));
    const QString candidate = gameDir.absoluteFilePath(cleanedRelative);
    QString current = gameDir.absolutePath();
    for (const QString& part : cleanedRelative.split('/', Qt::SkipEmptyParts)) {
        current = QDir(current).filePath(part);
        if (QFileInfo(current).isSymLink()) {
            *error = QStringLiteral("The selected file path contains a symbolic link.");
            return {};
        }
    }
    const QFileInfo info(candidate);
    if (!info.isFile()) {
        *error = QStringLiteral("The selected file is missing or outside the game folder.");
        return {};
    }
    return info.absoluteFilePath();
}

struct IniLoadResult {
    QString absolutePath;
    QByteArray bytes;
    QString text;
    QVariantList sections;
    QString error;
};

struct LogLoadResult {
    QString absolutePath;
    QString text;
    bool truncated = false;
    QString error;
};

IniLoadResult readIniFile(const QString& gamePath, const QString& relativePath) {
    IniLoadResult result;
    result.absolutePath = resolveFile(gamePath, relativePath, &result.error);
    if (result.absolutePath.isEmpty())
        return result;

    QFile file(result.absolutePath);
    if (!file.open(QIODevice::ReadOnly)) {
        result.error = fileReadError(relativePath, file.errorString());
        return result;
    }
    if (file.size() > MaximumIniBytes) {
        result.absolutePath.clear();
        result.error = QStringLiteral("This INI file is larger than the 2 MiB editing limit.");
        return result;
    }

    result.bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        result.absolutePath.clear();
        result.bytes.clear();
        result.error = fileReadError(relativePath, file.errorString());
        return result;
    }
    result.text = QString::fromUtf8(result.bytes);
    result.sections = IniParser::parseSections(result.text);
    return result;
}

LogLoadResult readLogFile(const QString& gamePath, const QString& relativePath) {
    LogLoadResult result;
    result.absolutePath = resolveFile(gamePath, relativePath, &result.error);
    if (result.absolutePath.isEmpty())
        return result;

    QFile file(result.absolutePath);
    if (!file.open(QIODevice::ReadOnly)) {
        result.error = fileReadError(relativePath, file.errorString());
        return result;
    }
    const qint64 size = file.size();
    result.truncated = size > MaximumLogBytes;
    if (result.truncated && !file.seek(size - MaximumLogBytes)) {
        result.absolutePath.clear();
        result.error = fileReadError(relativePath, file.errorString());
        return result;
    }
    QByteArray bytes = file.read(MaximumLogBytes);
    if (file.error() != QFileDevice::NoError) {
        result.absolutePath.clear();
        result.truncated = false;
        result.error = fileReadError(relativePath, file.errorString());
        return result;
    }
    if (result.truncated) {
        const qsizetype firstLine = bytes.indexOf('\n');
        if (firstLine >= 0)
            bytes.remove(0, firstLine + 1);
    }
    result.text = QString::fromUtf8(bytes);
    return result;
}

} // namespace

ModFileController::ModFileController(QObject* parent) : QObject(parent) {}

QString ModFileController::iniPath() const { return m_iniPath; }
QString ModFileController::iniText() const { return m_iniText; }
QVariantList ModFileController::iniSections() const { return m_iniSections; }
bool ModFileController::iniDirty() const { return m_iniText != m_iniOriginalText; }
bool ModFileController::iniLoading() const { return m_iniLoading; }
QString ModFileController::iniError() const { return m_iniError; }
QString ModFileController::logPath() const { return m_logPath; }
QString ModFileController::logText() const { return m_logText; }
bool ModFileController::logTruncated() const { return m_logTruncated; }
bool ModFileController::logLoading() const { return m_logLoading; }
QString ModFileController::logError() const { return m_logError; }

void ModFileController::loadIni(const QString& gamePath, const QString& relativePath) {
    loadIniInternal(gamePath, relativePath, false);
}

void ModFileController::loadIniInternal(const QString& gamePath, const QString& relativePath,
                                        bool force) {
    if (!force && m_iniPath == relativePath && m_iniGamePath == gamePath && iniDirty())
        return;

    const quint64 requestId = ++m_iniRequestId;
    m_iniPath = relativePath;
    m_iniGamePath = gamePath;
    m_iniAbsolutePath.clear();
    m_iniText.clear();
    m_iniOriginalText.clear();
    m_iniOriginalBytes.clear();
    m_iniSections.clear();
    m_iniError.clear();
    m_iniLoading = !relativePath.isEmpty();
    emit iniChanged();

    if (relativePath.isEmpty())
        return;

    auto* watcher = new QFutureWatcher<IniLoadResult>(this);
    connect(watcher, &QFutureWatcher<IniLoadResult>::finished, this, [this, watcher, requestId] {
        const IniLoadResult result = watcher->result();
        watcher->deleteLater();
        if (requestId != m_iniRequestId)
            return;

        m_iniLoading = false;
        m_iniError = result.error;
        if (result.error.isEmpty()) {
            m_iniAbsolutePath = result.absolutePath;
            m_iniOriginalBytes = result.bytes;
            m_iniOriginalText = result.text;
            m_iniText = result.text;
            m_iniSections = result.sections;
        }
        emit iniChanged();
    });
    watcher->setFuture(QtConcurrent::run(
        [gamePath, relativePath] { return readIniFile(gamePath, relativePath); }));
}

void ModFileController::setIniText(const QString& text) {
    if (m_iniText == text)
        return;
    m_iniText = text;
    m_iniError.clear();
    rebuildSections();
    emit iniChanged();
}

void ModFileController::setIniValue(int lineIndex, const QString& value) {
    setIniText(IniParser::replaceValue(m_iniText, lineIndex, value));
}

bool ModFileController::saveIni() {
    if (m_iniAbsolutePath.isEmpty()) {
        m_iniError = QStringLiteral("No configuration file is selected.");
        emit iniChanged();
        return false;
    }
    QString pathError;
    if (resolveFile(m_iniGamePath, m_iniPath, &pathError) != m_iniAbsolutePath) {
        m_iniError = QStringLiteral("The configuration file is no longer a regular file.");
        emit iniChanged();
        return false;
    }
    QByteArray currentBytes;
    {
        QFile currentFile(m_iniAbsolutePath);
        if (!currentFile.open(QIODevice::ReadOnly)) {
            m_iniError = fileReadError(m_iniPath, currentFile.errorString());
            emit iniChanged();
            return false;
        }
        if (currentFile.size() > MaximumIniBytes) {
            m_iniError =
                QStringLiteral("This file changed outside Satchel. Reload it before saving.");
            emit iniChanged();
            return false;
        }
        currentBytes = currentFile.readAll();
    }
    // Close the read handle before QSaveFile replaces the file: Windows
    // blocks the rename while the target is open.
    if (currentBytes != m_iniOriginalBytes) {
        m_iniError = QStringLiteral("This file changed outside Satchel. Reload it before saving.");
        emit iniChanged();
        return false;
    }
    QSaveFile file(m_iniAbsolutePath);
    const QByteArray updatedBytes = m_iniText.toUtf8();
    if (!file.open(QIODevice::WriteOnly) || file.write(updatedBytes) != updatedBytes.size() ||
        !file.commit()) {
        m_iniError = QStringLiteral("Could not save %1: %2").arg(m_iniPath, file.errorString());
        emit iniChanged();
        return false;
    }
    m_iniOriginalBytes = updatedBytes;
    m_iniOriginalText = m_iniText;
    m_iniError.clear();
    emit iniChanged();
    return true;
}

void ModFileController::revertIni() {
    if (m_iniText == m_iniOriginalText && m_iniError.isEmpty())
        return;
    m_iniText = m_iniOriginalText;
    m_iniError.clear();
    rebuildSections();
    emit iniChanged();
}

void ModFileController::reloadIni() {
    if (m_iniPath.isEmpty())
        return;
    const QString path = m_iniPath;
    const QString gamePath = m_iniGamePath;
    loadIniInternal(gamePath, path, true);
}

void ModFileController::loadLog(const QString& gamePath, const QString& relativePath) {
    const quint64 requestId = ++m_logRequestId;
    m_logPath = relativePath;
    m_logAbsolutePath.clear();
    m_logText.clear();
    m_logError.clear();
    m_logTruncated = false;
    m_logLoading = !relativePath.isEmpty();
    emit logChanged();

    if (relativePath.isEmpty()) {
        return;
    }

    auto* watcher = new QFutureWatcher<LogLoadResult>(this);
    connect(watcher, &QFutureWatcher<LogLoadResult>::finished, this, [this, watcher, requestId] {
        const LogLoadResult result = watcher->result();
        watcher->deleteLater();
        if (requestId != m_logRequestId)
            return;

        m_logLoading = false;
        m_logError = result.error;
        if (result.error.isEmpty()) {
            m_logAbsolutePath = result.absolutePath;
            m_logText = result.text;
            m_logTruncated = result.truncated;
        }
        emit logChanged();
    });
    watcher->setFuture(QtConcurrent::run(
        [gamePath, relativePath] { return readLogFile(gamePath, relativePath); }));
}

bool ModFileController::openLogExternally() const {
    if (m_logAbsolutePath.isEmpty())
        return false;
    return QDesktopServices::openUrl(QUrl::fromLocalFile(m_logAbsolutePath));
}

void ModFileController::rebuildSections() { m_iniSections = IniParser::parseSections(m_iniText); }
