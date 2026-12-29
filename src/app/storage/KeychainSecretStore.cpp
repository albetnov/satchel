#include "KeychainSecretStore.h"

#include <QEventLoop>
#if __has_include(<qt6keychain/keychain.h>)
#include <qt6keychain/keychain.h>
#elif __has_include(<qtkeychain/keychain.h>)
#include <qtkeychain/keychain.h>
#else
#error "QtKeychain headers were not found"
#endif

namespace {
QString serviceName() { return QStringLiteral("Satchel"); }

QString describeError(QKeychain::Error code, const QString& detail) {
    switch (code) {
    case QKeychain::NoError:
        return {};
    case QKeychain::EntryNotFound:
        return QStringLiteral("No saved secret was found in the OS keychain.");
    case QKeychain::CouldNotDeleteEntry:
        return QStringLiteral("The OS keychain could not delete the saved secret.");
    case QKeychain::AccessDeniedByUser:
        return QStringLiteral("Access to the OS keychain was denied.");
    case QKeychain::AccessDenied:
        return QStringLiteral("The OS keychain denied access.");
    case QKeychain::NoBackendAvailable:
        return QStringLiteral("No OS keychain is available on this system.");
    case QKeychain::NotImplemented:
        return QStringLiteral("The OS keychain is not supported on this system.");
    case QKeychain::OtherError:
        return detail.isEmpty() ? QStringLiteral("The OS keychain reported an error.") : detail;
    }
    return detail.isEmpty() ? QStringLiteral("The OS keychain reported an error.") : detail;
}

bool runJob(QKeychain::Job& job, QString* error) {
    QEventLoop loop;
    bool finished = false;
    QObject::connect(&job, &QKeychain::Job::finished, &loop, [&] {
        finished = true;
        loop.quit();
    });
    job.start();
    if (!finished)
        loop.exec();
    if (!finished) {
        if (error)
            *error = QStringLiteral("The OS keychain did not finish the request.");
        return false;
    }
    return true;
}

bool ensureBackend(QString* error) {
    if (QKeychain::isAvailable())
        return true;
    if (error)
        *error = describeError(QKeychain::NoBackendAvailable, {});
    return false;
}
} // namespace

QString KeychainSecretStore::read(const QString& key, QString* error) const {
    if (error)
        error->clear();
    if (!ensureBackend(error))
        return {};

    QKeychain::ReadPasswordJob job(serviceName());
    job.setAutoDelete(false);
    job.setKey(key);
    job.setInsecureFallback(false);
    if (!runJob(job, error))
        return {};
    if (job.error() == QKeychain::EntryNotFound)
        return {};
    if (job.error() != QKeychain::NoError) {
        if (error)
            *error = describeError(job.error(), job.errorString());
        return {};
    }
    return job.textData();
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool KeychainSecretStore::write(const QString& key, const QString& value, QString* error) {
    if (error)
        error->clear();
    if (!ensureBackend(error))
        return false;

    QKeychain::WritePasswordJob job(serviceName());
    job.setAutoDelete(false);
    job.setKey(key);
    job.setTextData(value);
    job.setInsecureFallback(false);
    if (!runJob(job, error))
        return false;
    if (job.error() != QKeychain::NoError) {
        if (error)
            *error = describeError(job.error(), job.errorString());
        return false;
    }
    return true;
}

bool KeychainSecretStore::remove(const QString& key, QString* error) {
    if (error)
        error->clear();
    if (!ensureBackend(error))
        return false;

    QKeychain::DeletePasswordJob job(serviceName());
    job.setAutoDelete(false);
    job.setKey(key);
    job.setInsecureFallback(false);
    if (!runJob(job, error))
        return false;
    if (job.error() == QKeychain::EntryNotFound)
        return true;
    if (job.error() != QKeychain::NoError) {
        if (error)
            *error = describeError(job.error(), job.errorString());
        return false;
    }
    return true;
}

SecretStore& defaultSecretStore() {
    static KeychainSecretStore store;
    return store;
}
