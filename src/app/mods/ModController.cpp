#include "ModController.h"

#include "../game/GameLocator.h"
#include "ModScanner.h"

#include <QDir>
#include <QDomDocument>
#include <QDomElement>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <utility>

namespace {
QString cleanPath(const QString& path) {
    return QDir::cleanPath(QDir::fromNativeSeparators(path.trimmed()));
}

QVariantMap readJsonMap(const QVariant& value) {
    const auto doc = QJsonDocument::fromJson(value.toString().toUtf8());
    return doc.object().toVariantMap();
}

bool isSafeRelativePath(const QString& path) {
    const QString normalized = QDir::fromNativeSeparators(path);
    const QString clean = QDir::cleanPath(normalized);
    return !normalized.isEmpty() && !QDir::isAbsolutePath(normalized) && clean == normalized &&
           clean != "." && clean != ".." && !clean.startsWith(QStringLiteral("../"));
}

QString lmlFolderKey(const QString& folder) {
    QString normalized = QDir::fromNativeSeparators(folder.trimmed());
    while (normalized.startsWith(QStringLiteral("./")))
        normalized.remove(0, 2);
    return QFileInfo(normalized).fileName().toCaseFolded();
}
} // namespace

ModController::ModController(QString settingsFilePath, QObject* parent)
    : QObject(parent), m_settingsFilePath(std::move(settingsFilePath)) {
    connect(&m_scanWatcher, &QFutureWatcher<QPair<QVariantMap, QString>>::finished, this, [this]() {
        const auto [result, scanError] = m_scanWatcher.result();
        setError(scanError);
        if (scanError.isEmpty()) {
            m_scannedAt = result.value("scannedAt").toString();
            m_baseMods = result.value("mods").toList();
            m_mods = m_baseMods;
            m_files = result.value("files").toList();
            applyOverrides();
            saveCache();
            emit scanResultChanged();
        }
        setScanning(false);
    });
}

QVariantList ModController::mods() const { return m_mods; }
QVariantList ModController::candidateFiles() const { return m_files; }
QString ModController::scannedAt() const { return m_scannedAt; }
QString ModController::gamePath() const { return m_gamePath; }
QString ModController::error() const { return m_error; }
bool ModController::scanning() const { return m_scanning; }

void ModController::setGamePath(const QString& path) {
    const QString normalized = cleanPath(path);
    if (m_gamePath == normalized)
        return;
    m_gamePath = normalized;
    m_mods.clear();
    m_baseMods.clear();
    m_files.clear();
    m_scannedAt.clear();
    m_overrides.clear();
    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    const QString prefix = QStringLiteral("Mods/");
    if (settings.value(prefix + "gamePath").toString() == normalized) {
        const QVariantMap cache = readJsonMap(settings.value(prefix + "cache"));
        m_overrides = readJsonMap(settings.value(prefix + "overrides"));
        if (cache.value("scanVersion").toInt() == 2) {
            m_scannedAt = cache.value("scannedAt").toString();
            m_baseMods = cache.value("mods").toList();
            m_mods = m_baseMods;
            m_files = cache.value("files").toList();
            applyOverrides();
        }
    }
    setError({});
    emit gamePathChanged();
    emit scanResultChanged();
}

bool ModController::hasSavedScan(const QString& path) const {
    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    const QVariantMap cache = readJsonMap(settings.value("Mods/cache"));
    return settings.value("Mods/gamePath").toString() == cleanPath(path) &&
           cache.value("scanVersion").toInt() == 2 && cache.contains("scannedAt") &&
           cache.contains("mods") && cache.contains("files");
}

void ModController::scanAsync(const QString& path) {
    if (m_scanning)
        return;
    setGamePath(path);
    setScanning(true);
    m_scanWatcher.setFuture(QtConcurrent::run([path]() {
        const QString validationError = GameLocator::validateGamePath(path);
        if (!validationError.isEmpty())
            return qMakePair(QVariantMap{}, validationError);
        return qMakePair(ModScanner::scan(path), QString{});
    }));
}

bool ModController::setModEnabled(const QString& modKey, bool enabled) {
    setError({});
    if (m_scanning) {
        setError(QStringLiteral("Wait for the mod scan to finish before changing a mod."));
        return false;
    }

    auto modelIt = std::find_if(m_mods.begin(), m_mods.end(), [&modKey](const QVariant& value) {
        return value.toMap().value("key").toString() == modKey;
    });
    auto baseIt =
        std::find_if(m_baseMods.begin(), m_baseMods.end(), [&modKey](const QVariant& value) {
            return value.toMap().value("key").toString() == modKey;
        });
    if (modelIt == m_mods.end() || baseIt == m_baseMods.end()) {
        setError(QStringLiteral(
            "This mod is no longer in the scanned inventory. Rescan and try again."));
        return false;
    }

    QVariantMap mod = modelIt->toMap();
    if (!mod.value("canToggle").toBool()) {
        const QString hint = mod.value("toggleHint").toString();
        setError(hint.isEmpty() ? QStringLiteral("This mod's enabled state cannot be managed.")
                                : hint);
        return false;
    }

    const QString state = mod.value("state").toString();
    const bool currentlyEnabled = state == "enabled";
    if (currentlyEnabled == enabled)
        return true;

    QString updatedPath = mod.value("path").toString();
    if (mod.value("type").toString() == "ASI") {
        if (!isSafeRelativePath(updatedPath) || updatedPath.contains('/')) {
            setError(QStringLiteral("The ASI path is not a safe game-folder path."));
            return false;
        }

        const QString currentName = QFileInfo(updatedPath).fileName();
        QString nextName;
        if (enabled) {
            if (!currentName.endsWith(QStringLiteral(".asi.disabled"), Qt::CaseInsensitive)) {
                setError(
                    QStringLiteral("The disabled ASI filename has changed. Rescan and try again."));
                return false;
            }
            nextName = currentName.left(currentName.size() - 9);
        } else {
            if (currentName.endsWith(QStringLiteral(".asi.disabled"), Qt::CaseInsensitive) ||
                !currentName.endsWith(QStringLiteral(".asi"), Qt::CaseInsensitive)) {
                setError(QStringLiteral("The ASI filename has changed. Rescan and try again."));
                return false;
            }
            nextName = currentName + QStringLiteral(".disabled");
        }

        const QDir root(m_gamePath);
        const QString sourcePath = root.filePath(currentName);
        const QString destinationPath = root.filePath(nextName);
        const QFileInfo sourceInfo(sourcePath);
        const QFileInfo destinationInfo(destinationPath);
        if (!sourceInfo.exists() || !sourceInfo.isFile() || sourceInfo.isSymLink()) {
            setError(QStringLiteral(
                "The ASI file is missing or is a symbolic link. Rescan and try again."));
            return false;
        }
        if (destinationInfo.exists() || destinationInfo.isSymLink()) {
            setError(
                QStringLiteral("Cannot toggle this ASI because %1 already exists.").arg(nextName));
            return false;
        }
        QFile source(sourcePath);
        if (!source.rename(destinationPath)) {
            setError(
                QStringLiteral("Could not rename %1: %2").arg(currentName, source.errorString()));
            return false;
        }
        updatedPath = std::move(nextName);
    } else if (mod.value("type").toString() == "LML") {
        if (!setLmlEnabled(updatedPath, enabled))
            return false;
    } else {
        setError(QStringLiteral("This mod type does not support enable and disable."));
        return false;
    }

    QVariantMap baseMod = baseIt->toMap();
    baseMod.insert("path", updatedPath);
    baseMod.insert("enabled", enabled);
    baseMod.insert("state", enabled ? QStringLiteral("enabled") : QStringLiteral("disabled"));
    *baseIt = baseMod;
    applyOverrides();
    saveCache();
    emit scanResultChanged();
    return true;
}

bool ModController::setLmlEnabled(const QString& relativePath, bool enabled) {
    if (!isSafeRelativePath(relativePath) ||
        !QDir::fromNativeSeparators(relativePath).startsWith(QStringLiteral("lml/"))) {
        setError(QStringLiteral("The LML folder path is not safe."));
        return false;
    }

    const QDir root(m_gamePath);
    const QFileInfo lmlInfo(root.filePath(QStringLiteral("lml")));
    const QFileInfo folderInfo(root.filePath(relativePath));
    if (!lmlInfo.isDir() || lmlInfo.isSymLink() || !folderInfo.isDir() || folderInfo.isSymLink()) {
        setError(QStringLiteral(
            "The LML folder is missing or is a symbolic link. Rescan and try again."));
        return false;
    }

    const QString xmlPath = root.filePath(QStringLiteral("lml/mods.xml"));
    const QFileInfo xmlInfo(xmlPath);
    if (!xmlInfo.exists() || !xmlInfo.isFile() || xmlInfo.isSymLink()) {
        setError(QStringLiteral("lml/mods.xml is missing or is a symbolic link."));
        return false;
    }

    QFile xmlFile(xmlPath);
    if (!xmlFile.open(QIODevice::ReadOnly)) {
        setError(QStringLiteral("Could not read lml/mods.xml: %1").arg(xmlFile.errorString()));
        return false;
    }

    QDomDocument document;
    const QDomDocument::ParseResult parseResult =
        document.setContent(&xmlFile, QDomDocument::ParseOption::PreserveSpacingOnlyNodes);
    xmlFile.close();
    if (!parseResult) {
        setError(QStringLiteral("Could not parse lml/mods.xml: %1").arg(parseResult.errorMessage));
        return false;
    }

    const QString folderKey = QFileInfo(relativePath).fileName().toCaseFolded();
    QDomElement target;
    int matchCount = 0;
    const QDomNodeList nodes = document.elementsByTagName(QStringLiteral("Mod"));
    for (int index = 0; index < nodes.size(); ++index) {
        const QDomElement modElement = nodes.at(index).toElement();
        if (lmlFolderKey(modElement.attribute(QStringLiteral("folder"))) != folderKey)
            continue;
        target = modElement;
        ++matchCount;
    }
    if (matchCount != 1) {
        setError(matchCount == 0 ? QStringLiteral("No matching entry exists in lml/mods.xml.")
                                 : QStringLiteral("Duplicate entries exist in lml/mods.xml."));
        return false;
    }

    QDomElement enabledElement = target.firstChildElement(QStringLiteral("Enabled"));
    if (enabledElement.isNull()) {
        setError(QStringLiteral("The LML entry has no enabled state in lml/mods.xml."));
        return false;
    }
    const QString currentValue = enabledElement.text().trimmed().toCaseFolded();
    if (currentValue != "true" && currentValue != "false") {
        setError(QStringLiteral("The enabled state in lml/mods.xml is not readable."));
        return false;
    }

    while (!enabledElement.firstChild().isNull())
        enabledElement.removeChild(enabledElement.firstChild());
    enabledElement.appendChild(
        document.createTextNode(enabled ? QStringLiteral("true") : QStringLiteral("false")));

    QSaveFile output(xmlPath);
    if (!output.open(QIODevice::WriteOnly)) {
        setError(QStringLiteral("Could not update lml/mods.xml: %1").arg(output.errorString()));
        return false;
    }
    const QByteArray contents = document.toByteArray(2);
    if (output.write(contents) != contents.size() || !output.commit()) {
        setError(QStringLiteral("Could not save lml/mods.xml: %1").arg(output.errorString()));
        return false;
    }
    return true;
}

bool ModController::associateFile(const QString& modKey, const QString& kind,
                                  const QString& relativePath) {
    if (kind != "ini" && kind != "log")
        return false;
    const bool fileExistsInScan =
        std::any_of(m_files.cbegin(), m_files.cend(), [&relativePath](const QVariant& item) {
            return item.toMap().value("path").toString() == relativePath;
        });
    const bool modExists =
        std::any_of(m_mods.cbegin(), m_mods.cend(), [&modKey](const QVariant& item) {
            return item.toMap().value("key").toString() == modKey;
        });
    if (!fileExistsInScan || !modExists)
        return false;
    QVariantMap override = m_overrides.value(modKey).toMap();
    override.insert(kind, relativePath);
    m_overrides.insert(modKey, override);
    applyOverrides();
    saveCache();
    emit scanResultChanged();
    return true;
}

void ModController::clearAssociation(const QString& modKey, const QString& kind) {
    if (kind != "ini" && kind != "log")
        return;
    QVariantMap override = m_overrides.value(modKey).toMap();
    override.remove(kind);
    if (override.isEmpty())
        m_overrides.remove(modKey);
    else
        m_overrides.insert(modKey, override);
    applyOverrides();
    saveCache();
    emit scanResultChanged();
}

void ModController::applyOverrides() {
    m_mods = m_baseMods;
    QSet<QString> availableFiles;
    for (const QVariant& candidate : std::as_const(m_files))
        availableFiles.insert(candidate.toMap().value("path").toString());
    for (QVariant& modValue : m_mods) {
        QVariantMap mod = modValue.toMap();
        const QVariantMap override = m_overrides.value(mod.value("key").toString()).toMap();
        for (const QString& kind : {QStringLiteral("ini"), QStringLiteral("log")}) {
            const QString chosen = override.value(kind).toString();
            if (!chosen.isEmpty() && availableFiles.contains(chosen)) {
                mod.insert(kind + "Path", chosen);
                mod.insert(kind + "Source", "manual");
            } else {
                mod.insert(kind + "Source", mod.value(kind + "Path").toString().isEmpty()
                                                ? QString{}
                                                : QStringLiteral("inferred"));
            }
            mod.insert(kind, !mod.value(kind + "Path").toString().isEmpty());
        }
        modValue = mod;
    }
}

void ModController::saveCache() {
    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    const QVariantMap cache{
        {"scanVersion", 2}, {"scannedAt", m_scannedAt}, {"mods", m_baseMods}, {"files", m_files}};
    settings.setValue("Mods/gamePath", m_gamePath);
    settings.setValue("Mods/cache", QString::fromUtf8(QJsonDocument::fromVariant(cache).toJson(
                                        QJsonDocument::Compact)));
    settings.setValue(
        "Mods/overrides",
        QString::fromUtf8(QJsonDocument::fromVariant(m_overrides).toJson(QJsonDocument::Compact)));
    settings.sync();
    if (settings.status() != QSettings::NoError)
        setError(QStringLiteral("Could not save mod scan to %1").arg(m_settingsFilePath));
}

void ModController::setError(const QString& error) {
    if (m_error == error)
        return;
    m_error = error;
    emit errorChanged();
}

void ModController::setScanning(bool scanning) {
    if (m_scanning == scanning)
        return;
    m_scanning = scanning;
    emit scanningChanged();
}
