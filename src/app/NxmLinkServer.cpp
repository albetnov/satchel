#include "NxmLinkServer.h"

#include <QDebug>
#include <QLocalSocket>
#include <QQuickWindow>
#include <QUrl>

#ifdef Q_OS_LINUX
#include <unistd.h>
#endif

#include "nexus/NexusModsController.h"

namespace {
QString redactedNxmUrl(const QString& rawUrl) {
    const QUrl url(rawUrl.trimmed());
    if (!url.isValid())
        return QStringLiteral("<invalid NXM URL>");
    return QStringLiteral("%1://%2%3").arg(url.scheme(), url.host(), url.path());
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

NxmLinkServer::StartResult NxmLinkServer::start(const QString& initialUrl) {
    if (m_server.listen(m_socketName)) {
        qInfo("NXM listener ready on %s", qPrintable(m_socketName));
        if (!initialUrl.isEmpty())
            qInfo("NXM startup link: %s", qPrintable(redactedNxmUrl(initialUrl)));
        QObject::connect(&m_server, &QLocalServer::newConnection, &m_server,
                         [this] { acceptConnections(); });
        return StartResult::Ready;
    }

    QLocalSocket forwardSocket;
    forwardSocket.connectToServer(m_socketName, QIODevice::WriteOnly);
    if (forwardSocket.waitForConnected(1500)) {
        const QByteArray message =
            initialUrl.isEmpty() ? QByteArrayLiteral("\n") : initialUrl.toUtf8() + '\n';
        if (forwardSocket.write(message) != message.size() ||
            !forwardSocket.waitForBytesWritten(1500)) {
            qWarning("NXM forwarding to the running instance failed on %s",
                     qPrintable(m_socketName));
            return StartResult::Failed;
        }
        if (initialUrl.isEmpty())
            qInfo("NXM show request forwarded to the running instance");
        else
            qInfo("NXM link forwarded to the running instance: %s",
                  qPrintable(redactedNxmUrl(initialUrl)));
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
