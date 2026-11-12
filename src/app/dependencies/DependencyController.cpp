#include "DependencyController.h"

#include "../game/GameLocator.h"
#include "DependencyScanner.h"

DependencyController::DependencyController(QString settingsFilePath, QObject* parent)
    : QObject(parent), m_store(std::move(settingsFilePath)) {}

QVariantMap DependencyController::scanResult() const { return m_scanResult.toVariantMap(); }
QString DependencyController::gamePath() const { return m_gamePath; }
QString DependencyController::error() const { return m_error; }

void DependencyController::setGamePath(const QString& path) {
    if (m_gamePath == path)
        return;
    m_gamePath = path;
    setError({});
    emit gamePathChanged();
    m_scanResult = DependencyScanResult::fromVariantMap(savedScan(path));
    emit scanResultChanged();
}

QVariantMap DependencyController::savedScan(const QString& path) const {
    return m_store.load(path);
}

QVariantMap DependencyController::scan(const QString& path) {
    setGamePath(path);
    const QString validationError = GameLocator::validateGamePath(path);
    if (!validationError.isEmpty()) {
        setError(validationError);
        m_scanResult = {};
        emit scanResultChanged();
        return {};
    }
    const DependencyScanResult scanResult = DependencyScanner::scan(path);
    const QVariantMap result = scanResult.toVariantMap();
    QString saveError;
    if (!m_store.save(path, result, &saveError)) {
        setError(saveError);
    } else {
        setError({});
    }
    m_scanResult = scanResult;
    emit scanResultChanged();
    return result;
}

void DependencyController::setError(const QString& error) {
    if (m_error == error)
        return;
    m_error = error;
    emit errorChanged();
}
