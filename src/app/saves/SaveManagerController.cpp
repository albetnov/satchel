#include "SaveManagerController.h"

#include "../dependencies/ArchiveExtractor.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

SaveManagerController::SaveManagerController(QString settingsFilePath, QObject* parent)
    : QObject(parent), m_settingsPath(std::move(settingsFilePath)) {}

SaveManagerController::~SaveManagerController() = default;

QVariantList SaveManagerController::profiles() const { return m_profiles; }
QVariantList SaveManagerController::saves() const { return m_saves; }
QString SaveManagerController::error() const { return m_error; }
bool SaveManagerController::pendingImportActive() const { return m_pendingActive; }
QString SaveManagerController::pendingSourceName() const { return m_pendingSourceName; }
QString SaveManagerController::pendingSourceOrigin() const { return m_pendingSourceOrigin; }
QString SaveManagerController::pendingError() const { return m_pendingError; }
QVariantList SaveManagerController::pendingCandidates() const { return m_pendingCandidates; }
QVariantMap SaveManagerController::pendingMetadata() const { return m_pendingMetadata; }
void SaveManagerController::scan(const QString& gamePath) {
    m_profiles.clear();
    QStringList roots;
    const QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    roots << QDir(docs).filePath("Rockstar Games/Red Dead Redemption 2/Profiles");
    if (!gamePath.isEmpty()) {
        QDir game(gamePath);
        game.cdUp();
        game.cdUp();
        const QString protonDocs =
            game.filePath("compatdata/1174180/pfx/drive_c/users/steamuser/Documents/Rockstar "
                          "Games/Red Dead Redemption 2/Profiles");
        roots << protonDocs;
    }
    for (const QString& root : roots) {
        const QFileInfoList dirs = QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QFileInfo& info : dirs) {
            bool seen = false;
            for (const QVariant& item : m_profiles)
                if (item.toMap().value("path").toString() == info.absoluteFilePath())
                    seen = true;
            if (!seen)
                m_profiles.append(
                    QVariantMap{{"name", info.fileName()}, {"path", info.absoluteFilePath()}});
        }
    }
    emit profilesChanged();
    if (!m_profiles.isEmpty())
        useProfile(m_profiles.first().toMap().value("path").toString());
    else {
        m_profilePath.clear();
        m_saves.clear();
        emit savesChanged();
    }
}
bool SaveManagerController::useProfile(const QString& path) {
    if (!QDir(path).exists()) {
        m_error = "Save profile folder is unavailable.";
        emit stateChanged();
        return false;
    }
    m_profilePath = path;
    scanProfile(path);
    return true;
}
void SaveManagerController::scanProfile(const QString& path) {
    m_saves.clear();
    const QFileInfoList files = QDir(path).entryInfoList({"SRDR3*"}, QDir::Files, QDir::Time);
    for (const QFileInfo& file : files) {
        m_saves.append(QVariantMap{
            {"name", file.fileName()},
            {"path", file.absoluteFilePath()},
            {"modified", file.lastModified().toLocalTime().toString("yyyy-MM-dd  HH:mm")},
            {"size", file.size()},
            {"backup", file.suffix() == "bak"}});
    }
    m_error.clear();
    emit savesChanged();
    emit stateChanged();
}
void SaveManagerController::resetPendingState() {
    m_pendingActive = false;
    m_pendingSourceName.clear();
    m_pendingSourceOrigin.clear();
    m_pendingError.clear();
    m_pendingCandidates.clear();
    m_pendingMetadata.clear();
    m_pendingStage.reset();
}

void SaveManagerController::clearPendingImport() {
    resetPendingState();
    emit pendingImportChanged();
}

bool SaveManagerController::stageImport(const QString& sourcePath, const QVariantMap& metadata) {
    resetPendingState();
    const QFileInfo source(sourcePath);
    m_pendingActive = true;
    m_pendingMetadata = metadata;
    m_pendingSourceName = metadata.value(QStringLiteral("fileName")).toString().trimmed();
    if (m_pendingSourceName.isEmpty())
        m_pendingSourceName = metadata.value(QStringLiteral("name")).toString().trimmed();
    if (m_pendingSourceName.isEmpty())
        m_pendingSourceName = source.fileName();
    m_pendingSourceOrigin =
        !metadata.value(QStringLiteral("modId")).toString().isEmpty() ||
                !metadata.value(QStringLiteral("sourceUrl")).toString().isEmpty()
            ? QStringLiteral("Nexus download")
            : QStringLiteral("Local file");
    if (sourcePath.trimmed().isEmpty() || !source.exists() || !source.isFile() ||
        source.isSymLink()) {
        m_pendingError = QStringLiteral("The selected save file is unavailable.");
        emit pendingImportChanged();
        return false;
    }
    m_pendingStage = std::make_unique<QTemporaryDir>();
    if (!m_pendingStage->isValid()) {
        m_pendingError = QStringLiteral("Could not prepare temporary storage for this save.");
        emit pendingImportChanged();
        return false;
    }
    const QDir stageDir(m_pendingStage->path());
    if (source.fileName().startsWith(QStringLiteral("SRDR3"))) {
        QString destination = stageDir.filePath(source.fileName());
        int counter = 2;
        while (QFileInfo::exists(destination)) {
            destination =
                stageDir.filePath(QStringLiteral("%1-%2").arg(counter++).arg(source.fileName()));
        }
        if (!QFile::copy(source.absoluteFilePath(), destination)) {
            m_pendingError = QStringLiteral("Could not stage the selected save file.");
            emit pendingImportChanged();
            return false;
        }
        const QFileInfo staged(destination);
        m_pendingCandidates.append(QVariantMap{{QStringLiteral("name"), staged.fileName()},
                                               {QStringLiteral("path"), staged.absoluteFilePath()},
                                               {QStringLiteral("size"), staged.size()}});
        emit pendingImportChanged();
        return true;
    }
    QStringList extractedFiles;
    QString extractionError;
    if (!ArchiveExtractor::extract(source.absoluteFilePath(), stageDir, extractedFiles,
                                   extractionError)) {
        m_pendingError =
            QStringLiteral("Could not open this save archive: %1")
                .arg(extractionError.isEmpty() ? QStringLiteral("not a supported archive.")
                                               : extractionError);
        emit pendingImportChanged();
        return false;
    }
    QStringList candidates;
    for (const QString& relativePath : std::as_const(extractedFiles)) {
        if (QFileInfo(relativePath).fileName().startsWith(QStringLiteral("SRDR3")))
            candidates.append(relativePath);
    }
    candidates.sort(Qt::CaseInsensitive);
    for (const QString& relativePath : std::as_const(candidates)) {
        const QFileInfo staged(stageDir.filePath(relativePath));
        if (!staged.isFile() || staged.isSymLink())
            continue;
        m_pendingCandidates.append(QVariantMap{{QStringLiteral("name"), relativePath},
                                               {QStringLiteral("path"), staged.absoluteFilePath()},
                                               {QStringLiteral("size"), staged.size()}});
    }
    if (m_pendingCandidates.isEmpty()) {
        m_pendingError =
            QStringLiteral("No RDR 2 Story Mode save (SRDR3…) was found in this archive.");
        emit pendingImportChanged();
        return false;
    }
    emit pendingImportChanged();
    return true;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool SaveManagerController::installSave(const QString& sourcePath, const QString& slot) {
    const QFileInfo source(sourcePath);
    if (m_profilePath.isEmpty() || !source.isFile() || !source.fileName().startsWith("SRDR3")) {
        m_error = "Choose an RDR 2 Story Mode save file (SRDR3…).";
        emit stateChanged();
        return false;
    }
    const QString target = QDir(m_profilePath).filePath(slot);
    if (QFileInfo::exists(target)) {
        const QString backupDir =
            QDir(m_profilePath)
                .filePath("Satchel Backups/" +
                          QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss"));
        if (!QDir().mkpath(backupDir) || !QFile::copy(target, QDir(backupDir).filePath(slot))) {
            m_error = "Could not back up the existing save. No files were replaced.";
            emit stateChanged();
            return false;
        }
    }
    const QString staging = target + ".satchel-new";
    QFile::remove(staging);
    if (!QFile::copy(sourcePath, staging)) {
        m_error = "Could not stage the selected save.";
        emit stateChanged();
        return false;
    }
    QFile::remove(target);
    if (!QFile::rename(staging, target)) {
        m_error = "Could not install the save file.";
        emit stateChanged();
        return false;
    }
    scanProfile(m_profilePath);
    return true;
}
