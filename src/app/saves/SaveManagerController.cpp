#include "SaveManagerController.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

SaveManagerController::SaveManagerController(QObject* parent) : QObject(parent) {
    m_settingsPath = QDir(QCoreApplication::applicationDirPath()).filePath("satchel.ini");
}
QVariantList SaveManagerController::profiles() const { return m_profiles; }
QVariantList SaveManagerController::saves() const { return m_saves; }
QString SaveManagerController::error() const { return m_error; }
bool SaveManagerController::backupPromptEnabled() const {
    return QSettings(m_settingsPath, QSettings::IniFormat)
        .value("saves/askBeforeBackup", true)
        .toBool();
}
void SaveManagerController::setBackupPromptEnabled(bool enabled) {
    QSettings settings(m_settingsPath, QSettings::IniFormat);
    settings.setValue("saves/askBeforeBackup", enabled);
}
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
