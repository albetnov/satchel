#pragma once

#include <QLocalServer>
#include <QPointer>
#include <QString>

class NexusModsController;
class QQuickWindow;
class QLocalSocket;

class NxmLinkServer final {
  public:
    enum class StartResult { Ready, Forwarded, Failed };

    NxmLinkServer();

    StartResult start(const QString& initialUrl);
    void attach(NexusModsController* controller, QQuickWindow* window);

  private:
    void acceptConnections();
    void handleSocket(QLocalSocket* socket);

    QLocalServer m_server;
    QString m_socketName;
    QPointer<NexusModsController> m_controller;
    QPointer<QQuickWindow> m_window;
};
