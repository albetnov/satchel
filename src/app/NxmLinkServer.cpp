#include "NxmLinkServer.h"

#include <QCryptographicHash>
#include <QDebug>
#include <QLocalSocket>
#include <QQuickWindow>
#include <QThread>
#include <QUrl>

#ifdef Q_OS_LINUX
#include <unistd.h>
#endif
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "nexus/NexusModsController.h"

namespace {
QString redactedNxmUrl(const QString& rawUrl) {
    const QUrl url(rawUrl.trimmed());
    if (!url.isValid())
        return QStringLiteral("<invalid NXM URL>");
    return QStringLiteral("%1://%2%3").arg(url.scheme(), url.host(), url.path());
}

bool forwardToRunningInstance(const QString& socketName, int timeoutMs, const QString& initialUrl) {
    QLocalSocket forwardSocket;
    forwardSocket.connectToServer(socketName, QIODevice::WriteOnly);
    if (!forwardSocket.waitForConnected(timeoutMs))
        return false;
    const QByteArray message =
        initialUrl.isEmpty() ? QByteArrayLiteral("\n") : initialUrl.toUtf8() + '\n';
    return forwardSocket.write(message) == message.size() &&
           forwardSocket.waitForBytesWritten(timeoutMs);
}

void logForwarded(const QString& initialUrl) {
    if (initialUrl.isEmpty())
        qInfo("NXM show request forwarded to the running instance");
    else
        qInfo("NXM link forwarded to the running instance: %s",
              qPrintable(redactedNxmUrl(initialUrl)));
}
} // namespace

NxmLinkServer::NxmLinkServer() {
#ifdef Q_OS_WIN
    m_socketName = QStringLiteral("satchel-nxm-%1")
                       .arg(qEnvironmentVariable(
                           "USERNAME", qEnvironmentVariable("USER", QStringLiteral("desktop"))));
#elif defined(Q_OS_LINUX)
    m_socketName = QStringLiteral("satchel-nxm-%1").arg(static_cast<qulonglong>(::getuid()));
#else
    m_socketName = QStringLiteral("satchel-nxm-%1")
                       .arg(qEnvironmentVariable("USER", QStringLiteral("desktop")));
#endif
}

NxmLinkServer::~NxmLinkServer() {
#ifdef Q_OS_WIN
    if (m_instanceMutex) {
        ReleaseMutex(static_cast<HANDLE>(m_instanceMutex));
        CloseHandle(static_cast<HANDLE>(m_instanceMutex));
        m_instanceMutex = nullptr;
    }
#endif
}

NxmLinkServer::StartResult NxmLinkServer::start(const QString& initialUrl) {
#ifdef Q_OS_WIN
    // Windows named pipes allow multiple server instances with the same name
    // (Qt creates them with PIPE_UNLIMITED_INSTANCES), so listen() alone cannot
    // detect an already-running Satchel. Forward first, then use a per-user
    // named mutex to claim single-instance ownership.
    if (forwardToRunningInstance(m_socketName, 500, initialUrl)) {
        logForwarded(initialUrl);
        return StartResult::Forwarded;
    }

    const QString hash = QString::fromLatin1(
        QCryptographicHash::hash(m_socketName.toUtf8(), QCryptographicHash::Sha1).toHex());
    const QString mutexName = QStringLiteral("Local\\satchel-nxm-%1").arg(hash);
    HANDLE mutex = CreateMutexW(nullptr, TRUE, reinterpret_cast<LPCWSTR>(mutexName.utf16()));
    if (!mutex) {
        qWarning("Could not create the NXM single-instance mutex");
        return StartResult::Failed;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(mutex);
        for (int attempt = 0; attempt < 10; ++attempt) {
            if (forwardToRunningInstance(m_socketName, 200, initialUrl)) {
                logForwarded(initialUrl);
                return StartResult::Forwarded;
            }
            QThread::msleep(100);
        }
        qWarning("Another Satchel instance owns the NXM listener but did not accept the request");
        return StartResult::Failed;
    }

    m_instanceMutex = mutex;
    if (!m_server.listen(m_socketName)) {
        qWarning("NXM listener failed on %s: %s", qPrintable(m_socketName),
                 qPrintable(m_server.errorString()));
        ReleaseMutex(mutex);
        CloseHandle(mutex);
        m_instanceMutex = nullptr;
        return StartResult::Failed;
    }
    qInfo("NXM listener ready on %s", qPrintable(m_socketName));
    if (!initialUrl.isEmpty())
        qInfo("NXM startup link: %s", qPrintable(redactedNxmUrl(initialUrl)));
    QObject::connect(&m_server, &QLocalServer::newConnection, &m_server,
                     [this] { acceptConnections(); });
    return StartResult::Ready;
#else
    if (m_server.listen(m_socketName)) {
        qInfo("NXM listener ready on %s", qPrintable(m_socketName));
        if (!initialUrl.isEmpty())
            qInfo("NXM startup link: %s", qPrintable(redactedNxmUrl(initialUrl)));
        QObject::connect(&m_server, &QLocalServer::newConnection, &m_server,
                         [this] { acceptConnections(); });
        return StartResult::Ready;
    }

    if (forwardToRunningInstance(m_socketName, 1500, initialUrl)) {
        logForwarded(initialUrl);
        return StartResult::Forwarded;
    }

    qWarning("NXM listener %s is stale; taking over", qPrintable(m_socketName));
    QLocalServer::removeServer(m_socketName);
    if (!m_server.listen(m_socketName)) {
        qWarning("NXM listener failed on %s: %s", qPrintable(m_socketName),
                 qPrintable(m_server.errorString()));
        return initialUrl.isEmpty() ? StartResult::Ready : StartResult::Failed;
    }
    if (!initialUrl.isEmpty())
        qInfo("NXM startup link: %s", qPrintable(redactedNxmUrl(initialUrl)));
    QObject::connect(&m_server, &QLocalServer::newConnection, &m_server,
                     [this] { acceptConnections(); });
    return StartResult::Ready;
#endif
}

void NxmLinkServer::attach(NexusModsController* controller, QQuickWindow* window) {
    m_controller = controller;
    m_window = window;
}

void NxmLinkServer::acceptConnections() {
    while (QLocalSocket* socket = m_server.nextPendingConnection())
        handleSocket(socket);
}

void NxmLinkServer::handleSocket(QLocalSocket* socket) {
    const auto processMessage = [this, socket] {
        if (!socket->canReadLine())
            return;
        const QString url = QString::fromUtf8(socket->readLine().trimmed());
        if (!url.isEmpty()) {
            qInfo("NXM link received: %s", qPrintable(redactedNxmUrl(url)));
            if (m_controller)
                m_controller->handleNxmUrl(url);
        } else {
            qInfo("NXM show request received");
        }
        if (m_window) {
            m_window->show();
            m_window->raise();
            m_window->requestActivate();
        }
        socket->deleteLater();
    };
    QObject::connect(socket, &QLocalSocket::readyRead, socket, processMessage);
    QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
    if (socket->bytesAvailable() > 0)
        processMessage();
}
