#pragma once

#include <QLocalServer>
#include <QPointer>
#include <QString>

class NexusModsController;
class QQuickWindow;
class QLocalSocket;

class NxmLinkServer final {
  public:
    // NOLINTNEXTLINE(performance-enum-size)
    enum class StartResult { Ready, Forwarded, Failed };

    NxmLinkServer();
    ~NxmLinkServer();

    StartResult start(const QString& initialUrl);
    void attach(NexusModsController* controller, QQuickWindow* window);

  private:
    void acceptConnections();
    void handleSocket(QLocalSocket* socket);

    QLocalServer m_server;
    QString m_socketName;
#ifdef Q_OS_WIN
    void* m_instanceMutex = nullptr;
#endif
    QPointer<NexusModsController> m_controller;
    QPointer<QQuickWindow> m_window;
};
