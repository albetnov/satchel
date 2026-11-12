#include <QDir>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <cstdio>

#include "dependencies/DependencyController.h"
#include "dependencies/DependencyInstaller.h"
#include "game/GameSetup.h"
#include "mods/ModController.h"
#include "mods/ModFileController.h"

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName("Satchel");
    app.setWindowIcon(QIcon(":/qt/qml/Rdr2ModManager/assets/icon.png"));
    QCoreApplication::setOrganizationName("Rdr2ModManager");
    QQuickStyle::setStyle("Basic");
    QFontDatabase::addApplicationFont(
        ":/qt/qml/Rdr2ModManager/assets/fonts/FiraSansCondensed-Bold.ttf");
    DependencyInstaller dependencyInstaller;
    GameSetup gameSetup;
    DependencyController dependencyController(gameSetup.settingsFilePath());
    ModController modController(gameSetup.settingsFilePath());
    ModFileController modFileController;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("dependencyInstaller", &dependencyInstaller);
    engine.rootContext()->setContextProperty("gameSetup", &gameSetup);
    engine.rootContext()->setContextProperty("dependencyController", &dependencyController);
    engine.rootContext()->setContextProperty("modController", &modController);
    engine.rootContext()->setContextProperty("modFileController", &modFileController);
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Rdr2ModManager", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;

    // Optional visual-review captures; all state belongs to the sample-data shell.
    const QStringList args = app.arguments();
    const auto captureIndex = args.indexOf("--capture");
    if (captureIndex >= 0 && captureIndex + 1 < args.size()) {
        const QString& directory = args.at(captureIndex + 1);
        QDir().mkpath(directory);
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        window->setProperty("gamePath", QStringLiteral("Sample game folder · visual preview"));
        window->setProperty("gameFolderSelected", false);
        window->setProperty("detectedGamePath", QString());
        window->setProperty("setupPath", QString());
        window->setProperty("setupError", QString());
        window->resize(1440, 900);
        QTimer::singleShot(700, &app, [window, directory] {
            window->grabWindow().save(directory + "/setup.png");
            window->setProperty("gameFolderSelected", true);
        });
        QTimer::singleShot(900, &app, [window, directory] {
            window->grabWindow().save(directory + "/desktop.png");
            window->setProperty("activeTab", 2);
        });
        QTimer::singleShot(1400, &app, [window, directory] {
            window->grabWindow().save(directory + "/logs.png");
            window->setProperty("page", 1);
        });
        QTimer::singleShot(1900, &app, [window, directory] {
            window->grabWindow().save(directory + "/dependencies.png");
            window->setProperty("page", 0);
            window->setProperty("activeTab", 0);
        });
        QTimer::singleShot(2400, &app, [window, directory] {
            window->grabWindow().save(directory + "/overview.png");
            window->setProperty("activeTab", 1);
            window->resize(900, 740);
            window->setProperty("compactDetail", true);
        });
        QTimer::singleShot(2900, &app, [window, directory] {
            window->grabWindow().save(directory + "/compact.png");
            window->setProperty("compactDetail", false);
            window->setProperty("searchQuery", QStringLiteral("nothing-matches"));
        });
        QTimer::singleShot(3400, &app, [window, directory, &app] {
            const bool saved = window->grabWindow().save(directory + "/empty.png");
            std::printf("Visual review captures saved to %s\n", qPrintable(directory));
            app.exit(saved ? 0 : 2);
        });
    }
    return app.exec();
}
