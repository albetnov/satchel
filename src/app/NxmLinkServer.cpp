#include "NxmLinkServer.h"

#include <QLocalSocket>
#include <QQuickWindow>

#ifdef Q_OS_LINUX
#include <unistd.h>
#endif

#include "nexus/NexusModsController.h"

NxmLinkServer::NxmLinkServer() {
#ifdef Q_OS_LINUX
    m_socketName = QStringLiteral("satchel-nxm-%1").arg(static_cast<qulonglong>(::getuid()));
#else
    m_socketName = QStringLiteral("satchel-nxm-%1").arg(qEnvironmentVariable("USER", "desktop"));
#endif
}

NxmLinkServer::StartResult NxmLinkServer::start(const QString& initialUrl) {
    if (m_server.listen(m_socketName)) {
        QObject::connect(&m_server, &QLocalServer::newConnection, &m_server,
                         [this] { acceptConnections(); });
        return StartResult::Ready;
    }

    QLocalSocket forwardSocket;
    forwardSocket.connectToServer(m_socketName, QIODevice::WriteOnly);
    const bool connected = forwardSocket.waitForConnected(1500);
    if (connected && !initialUrl.isEmpty()) {
        const QByteArray message = initialUrl.toUtf8() + '\n';
        return forwardSocket.write(message) == message.size() &&
                       forwardSocket.waitForBytesWritten(1500)
                   ? StartResult::Forwarded
                   : StartResult::Failed;
    }

    if (!connected) {
        QLocalServer::removeServer(m_socketName);
        if (!m_server.listen(m_socketName))
            return initialUrl.isEmpty() ? StartResult::Ready : StartResult::Failed;
        QObject::connect(&m_server, &QLocalServer::newConnection, &m_server,
                         [this] { acceptConnections(); });
    }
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
    QObject::connect(socket, &QLocalSocket::readyRead, socket, [this, socket] {
        if (!socket->canReadLine())
            return;
        const QString url = QString::fromUtf8(socket->readLine().trimmed());
        if (!url.isEmpty() && m_controller)
            m_controller->handleNxmUrl(url);
        if (m_window) {
            m_window->show();
            m_window->raise();
            m_window->requestActivate();
        }
        socket->deleteLater();
    });
    QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
}
