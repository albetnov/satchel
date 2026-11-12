#include "ModFileController.h"
#include "../ini/IniParser.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QUrl>
#include <utility>

namespace {
constexpr qint64 MaximumLogBytes = 1024LL * 1024LL;
constexpr qint64 MaximumIniBytes = 2LL * 1024LL * 1024LL;

QString fileReadError(const QString& path, const QString& detail) {
    return QStringLiteral("Could not read %1: %2").arg(path, detail);
}

} // namespace

ModFileController::ModFileController(QObject* parent) : QObject(parent) {}

QString ModFileController::iniPath() const { return m_iniPath; }
QString ModFileController::iniText() const { return m_iniText; }
QVariantList ModFileController::iniSections() const { return m_iniSections; }
bool ModFileController::iniDirty() const { return m_iniText != m_iniOriginalText; }
QString ModFileController::iniError() const { return m_iniError; }
QString ModFileController::logPath() const { return m_logPath; }
QString ModFileController::logText() const { return m_logText; }
bool ModFileController::logTruncated() const { return m_logTruncated; }
QString ModFileController::logError() const { return m_logError; }

void ModFileController::loadIni(const QString& gamePath, const QString& relativePath) {
    m_iniGamePath = gamePath;
    QString error;
    if (relativePath.isEmpty()) {
        m_iniGamePath = gamePath;
        m_iniPath.clear();
        m_iniAbsolutePath.clear();
        m_iniText.clear();
        m_iniOriginalText.clear();
        m_iniOriginalBytes.clear();
        m_iniSections.clear();
        m_iniError.clear();
        emit iniChanged();
        return;
    }
    QString absolutePath = resolveFile(gamePath, relativePath, &error);
    if (absolutePath.isEmpty()) {
        m_iniGamePath = gamePath;
        m_iniPath = relativePath;
        m_iniAbsolutePath.clear();
        m_iniText.clear();
        m_iniOriginalText.clear();
        m_iniOriginalBytes.clear();
        m_iniSections.clear();
        m_iniError = std::move(error);
        emit iniChanged();
        return;
    }
    if (m_iniAbsolutePath == absolutePath && iniDirty())
        return;
    QFile file(absolutePath);
    if (!file.open(QIODevice::ReadOnly)) {
        m_iniPath = relativePath;
        m_iniAbsolutePath = std::move(absolutePath);
        m_iniError = fileReadError(relativePath, file.errorString());
        emit iniChanged();
        return;
    }
    if (file.size() > MaximumIniBytes) {
        m_iniPath = relativePath;
        m_iniAbsolutePath.clear();
        m_iniText.clear();
        m_iniOriginalText.clear();
        m_iniOriginalBytes.clear();
        m_iniSections.clear();
        m_iniError = QStringLiteral("This INI file is larger than the 2 MiB editing limit.");
        emit iniChanged();
        return;
    }
    m_iniPath = relativePath;
    m_iniGamePath = gamePath;
    m_iniAbsolutePath = std::move(absolutePath);
    m_iniOriginalBytes = file.readAll();
    m_iniOriginalText = QString::fromUtf8(m_iniOriginalBytes);
    m_iniText = m_iniOriginalText;
    m_iniError.clear();
    rebuildSections();
    emit iniChanged();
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
    const QFileInfo info(m_iniAbsolutePath);
    if (info.isSymLink() || !info.isFile()) {
        m_iniError = QStringLiteral("The configuration file is no longer a regular file.");
        emit iniChanged();
        return false;
    }
    QFile currentFile(m_iniAbsolutePath);
    if (!currentFile.open(QIODevice::ReadOnly)) {
        m_iniError = fileReadError(m_iniPath, currentFile.errorString());
        emit iniChanged();
        return false;
    }
    if (currentFile.size() > MaximumIniBytes || currentFile.readAll() != m_iniOriginalBytes) {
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
    m_iniAbsolutePath.clear();
    loadIni(gamePath, path);
}

void ModFileController::loadLog(const QString& gamePath, const QString& relativePath) {
    m_logPath = relativePath;
    m_logAbsolutePath.clear();
    m_logText.clear();
    m_logError.clear();
    m_logTruncated = false;
    if (relativePath.isEmpty()) {
        emit logChanged();
        return;
    }
    QString absolutePath = resolveFile(gamePath, relativePath, &m_logError);
    if (absolutePath.isEmpty()) {
        emit logChanged();
        return;
    }
    QFile file(absolutePath);
    if (!file.open(QIODevice::ReadOnly)) {
        m_logError = fileReadError(relativePath, file.errorString());
        emit logChanged();
        return;
    }
    const qint64 size = file.size();
    m_logTruncated = size > MaximumLogBytes;
    if (m_logTruncated && !file.seek(size - MaximumLogBytes)) {
        m_logError = fileReadError(relativePath, file.errorString());
        emit logChanged();
        return;
    }
    QByteArray bytes = file.read(MaximumLogBytes);
    if (m_logTruncated) {
        const qsizetype firstLine = bytes.indexOf('\n');
        if (firstLine >= 0)
            bytes.remove(0, firstLine + 1);
    }
    m_logText = QString::fromUtf8(bytes);
    m_logAbsolutePath = std::move(absolutePath);
    emit logChanged();
}

bool ModFileController::openLogExternally() const {
    if (m_logAbsolutePath.isEmpty())
        return false;
    return QDesktopServices::openUrl(QUrl::fromLocalFile(m_logAbsolutePath));
}

void ModFileController::rebuildSections() { m_iniSections = IniParser::parseSections(m_iniText); }

QString ModFileController::resolveFile(const QString& gamePath, const QString& relativePath,
                                       QString* error) const {
    const QString cleanedRelative = QDir::cleanPath(QDir::fromNativeSeparators(relativePath));
    if (QDir::isAbsolutePath(cleanedRelative) || cleanedRelative != relativePath ||
        cleanedRelative == QStringLiteral("..") ||
        cleanedRelative.startsWith(QStringLiteral("../"))) {
        *error = QStringLiteral("The selected file path is invalid.");
        return {};
    }
    const QDir gameDir(QDir::cleanPath(QDir::fromNativeSeparators(gamePath)));
    const QString candidate = gameDir.absoluteFilePath(cleanedRelative);
    const QFileInfo info(candidate);
    if (info.isSymLink() || !info.isFile() || info.absolutePath() != gameDir.absolutePath()) {
        *error = QStringLiteral("The selected file is missing or outside the game folder.");
        return {};
    }
    return info.absoluteFilePath();
}
