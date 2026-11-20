#include <QDir>
#include <QDirIterator>
#include <QFile>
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
    QCoreApplication::setApplicationVersion(QStringLiteral(SATCHEL_VERSION));
    app.setWindowIcon(QIcon(":/qt/qml/Rdr2ModManager/assets/icon.png"));
    QQuickStyle::setStyle("Basic");
    QFontDatabase::addApplicationFont(
        ":/qt/qml/Rdr2ModManager/assets/fonts/FiraSansCondensed-Bold.ttf");
    DependencyInstaller dependencyInstaller;
    GameSetup gameSetup;
    DependencyController dependencyController(gameSetup.settingsFilePath());
    ModController modController(gameSetup.settingsFilePath());
    ModFileController modFileController;
    QQmlApplicationEngine engine;
    QFile satchelLicense(":/qt/qml/Rdr2ModManager/LICENSE");
    const QString satchelLicenseText = satchelLicense.open(QIODevice::ReadOnly)
                                           ? QString::fromUtf8(satchelLicense.readAll())
                                           : QStringLiteral("License text could not be loaded.");
    engine.rootContext()->setContextProperty("satchelLicenseText", satchelLicenseText);
    QFile fontLicense(":/qt/qml/Rdr2ModManager/assets/fonts/OFL.txt");
    const QString fontLicenseText = fontLicense.open(QIODevice::ReadOnly)
                                        ? QString::fromUtf8(fontLicense.readAll())
                                        : QStringLiteral("License text could not be loaded.");
    engine.rootContext()->setContextProperty("fontLicenseText", fontLicenseText);
    QVariantList licenseNotices;
    QDirIterator licenseFiles(":/qt/qml/Rdr2ModManager/assets/licenses", {"*.txt"}, QDir::Files,
                              QDirIterator::Subdirectories);
    while (licenseFiles.hasNext()) {
        const QString path = licenseFiles.next();
        QFile file(path);
        if (file.open(QIODevice::ReadOnly)) {
            const QFileInfo info(file);
            licenseNotices.append(QVariantMap{{"component", info.dir().dirName()},
                                              {"name", info.completeBaseName()},
                                              {"text", QString::fromUtf8(file.readAll())}});
        }
    }
    engine.rootContext()->setContextProperty("licenseNotices", licenseNotices);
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
        QTimer::singleShot(3400, &app, [window, directory] {
            window->grabWindow().save(directory + "/empty.png");
            window->resize(1440, 900);
            window->setProperty("page", 2);
        });
        QTimer::singleShot(3900, &app, [window, directory] {
            window->grabWindow().save(directory + "/about.png");
            window->resize(760, 620);
        });
        QTimer::singleShot(4400, &app, [window, directory, &app] {
            const bool saved = window->grabWindow().save(directory + "/about-compact.png");
            window->setProperty("page", 0);
            window->setProperty("searchQuery", QString{});
            window->resize(760, 620);
            if (QObject* packageImport = window->findChild<QObject*>("packageImport")) {
                QVariantList conflicts;
                for (int index = 0; index < 12; ++index)
                    conflicts.append(QStringLiteral("lml/Existing Mod/files/replaced-file-%1.dat")
                                         .arg(index + 1));
                packageImport->setProperty(
                    "packagePreview", QVariantMap{{"suggestedTarget", "MIXED"},
                                                  {"conflicts", conflicts},
                                                  {"lmlFolders", QStringList{"Base", "Extras"}},
                                                  {"mixedLayout", true},
                                                  {"count", conflicts.size()},
                                                  {"error", QString{}}});
                packageImport->setProperty("packagePath", QStringLiteral("sample-package.zip"));
                packageImport->setProperty("packageName", QStringLiteral("Sample package"));
                packageImport->setProperty("packageTarget", QStringLiteral("MIXED"));
                packageImport->setProperty("packageDialogMode", QStringLiteral("preview"));
            }
            QTimer::singleShot(500, &app, [window, directory, &app, saved] {
                const bool conflictSaved =
                    window->grabWindow().save(directory + "/package-conflicts-compact.png");
                std::printf("Visual review captures saved to %s\n", qPrintable(directory));
                app.exit(saved && conflictSaved ? 0 : 2);
            });
        });
    }
    return app.exec();
}
