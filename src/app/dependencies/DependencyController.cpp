#include "DependencyController.h"

#include "../game/GameLocator.h"
#include "../storage/AppDatabase.h"
#include "DependencyScanner.h"
#include <QtConcurrent/QtConcurrentRun>
#include <utility>

DependencyController::DependencyController(AppDatabase& database, QObject* parent)
    : QObject(parent), m_store(database) {
    connect(&m_scanWatcher, &QFutureWatcher<QPair<DependencyScanResult, QString>>::finished, this,
            [this]() {
                const auto [scanResult, scanError] = m_scanWatcher.result();
                QString error = scanError;
                if (error.isEmpty()) {
                    QString saveError;
                    if (!m_store.save(m_scanPath, scanResult.toVariantMap(), &saveError))
                        error = std::move(saveError);
                }
                setError(error);
                m_scanResult = scanResult;
                emit scanResultChanged();
                refreshDinput8Loader();
                setScanning(false);
            });
}

QVariantMap DependencyController::scanResult() const {
    QVariantMap result = m_scanResult.toVariantMap();
    if (!result.isEmpty() && !m_gamePath.isEmpty()) {
        const QVariant version = m_store.load(m_gamePath).value("optiscalerVersion");
        if (version.isValid())
            result.insert("optiscalerVersion", version);
    }
    return result;
}
QString DependencyController::gamePath() const { return m_gamePath; }
QString DependencyController::error() const { return m_error; }
bool DependencyController::scanning() const { return m_scanning; }
bool DependencyController::dinput8LoaderPresent() const { return m_dinput8LoaderPresent; }

void DependencyController::refreshDinput8Loader() {
    const bool present = DependencyScanner::hasDinput8Loader(m_gamePath);
    if (present == m_dinput8LoaderPresent)
        return;
    m_dinput8LoaderPresent = present;
    emit dinput8LoaderPresentChanged();
}

void DependencyController::setGamePath(const QString& path) {
    if (m_gamePath == path)
        return;
    m_gamePath = path;
    setError({});
    emit gamePathChanged();
    m_scanResult = DependencyScanResult::fromVariantMap(savedScan(path));
    emit scanResultChanged();
    refreshDinput8Loader();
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
    const DependencyScanResult scanned = DependencyScanner::scan(path);
    const QVariantMap result = scanned.toVariantMap();
    QString saveError;
    if (!m_store.save(path, result, &saveError))
        setError(saveError);
    else
        setError({});
    m_scanResult = scanned;
    emit scanResultChanged();
    refreshDinput8Loader();
    return scanResult();
}

void DependencyController::scanAsync(const QString& path) {
    if (m_scanning)
        return;
    setGamePath(path);
    m_scanPath = path;
    refreshDinput8Loader();
    setScanning(true);
    m_scanWatcher.setFuture(QtConcurrent::run([path]() {
        const QString validationError = GameLocator::validateGamePath(path);
        if (!validationError.isEmpty())
            return qMakePair(DependencyScanResult{}, validationError);
        return qMakePair(DependencyScanner::scan(path), QString{});
    }));
}

void DependencyController::setError(const QString& error) {
    if (m_error == error)
        return;
    m_error = error;
    emit errorChanged();
}

void DependencyController::setScanning(bool scanning) {
    if (m_scanning == scanning)
        return;
    m_scanning = scanning;
    emit scanningChanged();
}
