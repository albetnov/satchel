#include "NxmLinkServer.h"
#include "VisualReviewCapture.h"
#include "browse/BrowseController.h"
#include "conflicts/ConflictController.h"
#include "conflicts/ConflictScanMain.h"
#include "dependencies/DependencyController.h"
#include "dependencies/DependencyInstaller.h"
#include "diagnostics/DiagnosticMain.h"
#include "diagnostics/ExceptionReporterController.h"
#include "game/AppSettings.h"
#include "game/GameLaunchController.h"
#include "game/GameSetup.h"
#include "mods/ModController.h"
#include "mods/ModFileController.h"
#include "nexus/NexusModsController.h"
#include "saves/SaveManagerController.h"
#include "storage/AppDatabase.h"
#include "storage/LegacyIniMigration.h"
#include "storage/SecretStore.h"
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QMutex>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <cstdio>
#include <windows.h>
#endif

namespace {
QMutex g_logMutex;
QString g_logFilePath;
QtMessageHandler g_previousMessageHandler = nullptr;

QString defaultLogFilePath() {
    QString directory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (directory.isEmpty())
        directory = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("logs"));
    QDir().mkpath(directory);
    return QDir(directory).filePath(QStringLiteral("satchel.log"));
}

void fileMessageHandler(QtMsgType type, const QMessageLogContext& context, const QString& message) {
    static constexpr const char* levels[] = {"DEBUG", "INFO", "WARNING", "CRITICAL", "FATAL"};
    const int levelIndex = static_cast<int>(type);
    const char* level = levelIndex >= 0 && levelIndex < 5 ? levels[levelIndex] : "UNKNOWN";
    QString line = QStringLiteral("%1 [%2] %3")
                       .arg(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs),
                            QString::fromLatin1(level), message);
    if (context.category && *context.category)
        line += QStringLiteral(" (%1)").arg(QString::fromUtf8(context.category));
    line += QLatin1Char('\n');
    {
        QMutexLocker locker(&g_logMutex);
        QFile file(g_logFilePath);
        if (file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
            file.write(line.toUtf8());
    }
    if (g_previousMessageHandler)
        g_previousMessageHandler(type, context, message);
}

void installFileLogging() {
    g_logFilePath = defaultLogFilePath();
    if (QFileInfo(g_logFilePath).size() > 5LL * 1024 * 1024) {
        const QString rotated = g_logFilePath + QStringLiteral(".1");
        QFile::remove(rotated);
        QFile::rename(g_logFilePath, rotated);
    }
    g_previousMessageHandler = qInstallMessageHandler(fileMessageHandler);
}

#ifdef Q_OS_WIN
void attachParentConsole() {
    if (!AttachConsole(ATTACH_PARENT_PROCESS))
        return;
#ifdef _MSC_VER
    FILE* stream = nullptr;
    freopen_s(&stream, "CONOUT$", "w", stdout);
    freopen_s(&stream, "CONOUT$", "w", stderr);
    freopen_s(&stream, "CONIN$", "r", stdin);
#else
    std::freopen("CONOUT$", "w", stdout);
    std::freopen("CONOUT$", "w", stderr);
    std::freopen("CONIN$", "r", stdin);
#endif
}

bool takeConsoleFlag(int& argc, char* argv[]) {
    bool requested = false;
    for (int index = 1; index < argc; ++index) {
        if (QByteArray(argv[index]) != "--console")
            continue;
        requested = true;
        for (int moveIndex = index; moveIndex + 1 < argc; ++moveIndex)
            argv[moveIndex] = argv[moveIndex + 1];
        --argc;
        --index;
    }
    return requested;
}
#endif

void registerNxmSchemeHandler() {
#ifdef Q_OS_WIN
    const QString executable = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    // Windows substitutes %1 with the URL; keep it literal for the registry.
    const QString command = QLatin1Char('"') + executable + QStringLiteral("\" --nxm \"%1\"");
    QSettings protocol(QStringLiteral("HKEY_CURRENT_USER\\Software\\Classes\\nxm"),
                       QSettings::NativeFormat);
    const QString previousCommand =
        protocol.value(QStringLiteral("shell/open/command/.")).toString();
    protocol.setValue(QStringLiteral("."), QStringLiteral("URL:NXM Protocol"));
    protocol.setValue(QStringLiteral("URL Protocol"), QString{});
    protocol.beginGroup(QStringLiteral("shell/open/command"));
    protocol.setValue(QStringLiteral("."), command);
    protocol.endGroup();
    protocol.sync();
    if (protocol.status() != QSettings::NoError) {
        qWarning("Could not register the NXM protocol handler in HKCU.");
    } else {
        if (!previousCommand.isEmpty() && previousCommand != command)
            qInfo("Updated NXM handler command: %s", qPrintable(command));
        else
            qInfo("Registered NXM handler command: %s", qPrintable(command));
    }
#elif defined(Q_OS_LINUX)
    const QString configPath =
        QDir(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation))
            .filePath(QStringLiteral("mimeapps.list"));
    const QStringList mimeAppsPaths{
        configPath,
        QDir(QDir::homePath()).filePath(QStringLiteral(".local/share/applications/mimeapps.list")),
        QStringLiteral("/usr/local/share/applications/mimeapps.list"),
        QStringLiteral("/usr/share/applications/mimeapps.list")};
    bool hasNxmDefault = false;
    for (const QString& path : mimeAppsPaths) {
        QFile existing(path);
        if (!existing.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        bool inDefaults = false;
        while (!existing.atEnd()) {
            const QString line = QString::fromUtf8(existing.readLine()).trimmed();
            if (line.startsWith(QLatin1Char('['))) {
                inDefaults = line == QStringLiteral("[Default Applications]");
            } else if (inDefaults && line.startsWith(QStringLiteral("x-scheme-handler/nxm=")) &&
                       !line.section(QLatin1Char('='), 1).trimmed().isEmpty()) {
                hasNxmDefault = true;
            }
        }
    }
    const QString applications =
        QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
    if (applications.isEmpty() || !QDir().mkpath(applications))
        return;
    QFile desktopFile(QDir(applications).filePath(QStringLiteral("satchel-nxm.desktop")));
    if (!desktopFile.open(QIODevice::WriteOnly | QIODevice::Text))
        return;
    // AppImage exposes its stable, user-facing path here. The executable path
    // above points into AppImage's temporary mount and stops working after exit.
    QString executable = qEnvironmentVariable("APPIMAGE");
    if (executable.isEmpty())
        executable = QCoreApplication::applicationFilePath();
    executable.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    executable.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    desktopFile.write(QStringLiteral("[Desktop Entry]\nType=Application\nName=Satchel NXM Handler\n"
                                     "NoDisplay=true\nMimeType=x-scheme-handler/nxm;\n"
                                     "Exec=\"%1\" --nxm \"%u\"\n")
                          .arg(executable)
                          .toUtf8());
    desktopFile.close();
    if (hasNxmDefault)
        return;

    QFile mimeApps(configPath);
    if (!mimeApps.open(QIODevice::ReadWrite | QIODevice::Text))
        return;
    QString contents = QString::fromUtf8(mimeApps.readAll());
    const QString section = QStringLiteral("[Default Applications]");
    const QString entry = QStringLiteral("x-scheme-handler/nxm=satchel-nxm.desktop");
    const qsizetype sectionStart = contents.indexOf(section);
    if (sectionStart < 0) {
        if (!contents.isEmpty() && !contents.endsWith(QLatin1Char('\n')))
            contents.append(QLatin1Char('\n'));
        contents.append(section + QLatin1Char('\n') + entry + QLatin1Char('\n'));
    } else {
        qsizetype insertion = contents.indexOf(QLatin1Char('\n'), sectionStart);
        if (insertion < 0)
            insertion = contents.size();
        else
            ++insertion;
        while (insertion < contents.size()) {
            const qsizetype nextLine = contents.indexOf(QLatin1Char('\n'), insertion);
            const QString line = contents.mid(insertion, nextLine < 0 ? contents.size() - insertion
                                                                      : nextLine - insertion);
            if (line.trimmed().startsWith(QLatin1Char('[')))
                break;
            if (line.trimmed().startsWith(QStringLiteral("x-scheme-handler/nxm=")))
                return;
            if (nextLine < 0) {
                insertion = contents.size();
                break;
            }
            insertion = nextLine + 1;
        }
        contents.insert(insertion, entry + QLatin1Char('\n'));
    }
    mimeApps.resize(0);
    mimeApps.seek(0);
    mimeApps.write(contents.toUtf8());
#endif
}
} // namespace

int main(int argc, char* argv[]) {
    if (argc > 1 && QByteArray(argv[1]) == "--diagnostic-report")
        return runDiagnosticReport(argc, argv);
    if (argc > 1 && QByteArray(argv[1]) == "--scan-conflicts")
        return runConflictScan(argc, argv);
#ifdef Q_OS_WIN
    if (takeConsoleFlag(argc, argv))
        attachParentConsole();
#endif
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName("Satchel");
    QCoreApplication::setApplicationVersion(QStringLiteral(SATCHEL_VERSION));
    installFileLogging();
    qInfo("Satchel %s starting; log file: %s", SATCHEL_VERSION, qPrintable(g_logFilePath));
    registerNxmSchemeHandler();
    const QStringList initialArguments = app.arguments();
    QString initialNxmUrl;
    for (qsizetype index = 1; index < initialArguments.size(); ++index) {
        if (initialArguments.at(index).startsWith(QStringLiteral("nxm://"))) {
            initialNxmUrl = initialArguments.at(index);
            break;
        }
        if (initialArguments.at(index) == QStringLiteral("--nxm") &&
            index + 1 < initialArguments.size()) {
            initialNxmUrl = initialArguments.at(index + 1);
            break;
        }
    }
    NxmLinkServer nxmLinkServer;
    const NxmLinkServer::StartResult nxmStart = nxmLinkServer.start(initialNxmUrl);
    if (nxmStart == NxmLinkServer::StartResult::Forwarded)
        return 0;
    if (nxmStart == NxmLinkServer::StartResult::Failed)
        return 1;
    app.setWindowIcon(QIcon(":/qt/qml/Satchel/assets/icon.png"));
    QQuickStyle::setStyle("Basic");
    QFontDatabase::addApplicationFont(":/qt/qml/Satchel/assets/fonts/FiraSansCondensed-Bold.ttf");
    GameSetup gameSetup;
    AppDatabase database(AppSettings::defaultDatabaseFilePath());
    QString storageError;
    if (!database.open(&storageError)) {
        qCritical("%s", qPrintable(storageError));
        return 1;
    }
    ModCatalogStore modCatalogStore(database);
    DependencyScanStore dependencyScanStore(database);
    DownloadLibraryStore downloadLibraryStore(database);
    if (!LegacyIniMigration::run(gameSetup.settingsFilePath(), database, modCatalogStore,
                                 dependencyScanStore, downloadLibraryStore, defaultSecretStore(),
                                 &storageError))
        qWarning("%s", qPrintable(storageError));

    DependencyInstaller dependencyInstaller;
    dependencyInstaller.setDatabase(&database);
    DependencyController dependencyController(database);
    ModController modController(database);
    GameLaunchController gameLaunchController;
    gameLaunchController.setSettingsFilePath(gameSetup.settingsFilePath());
    ModFileController modFileController;
    BrowseController browseController;
    NexusModsController nexusModsController(gameSetup.settingsFilePath(), database);
    SaveManagerController saveManagerController(gameSetup.settingsFilePath());
    ConflictController conflictController;
    diagnostics::ExceptionReporterController exceptionReporterController;
    QQmlApplicationEngine engine;
    QFile satchelLicense(":/qt/qml/Satchel/LICENSE");
    const QString satchelLicenseText = satchelLicense.open(QIODevice::ReadOnly)
                                           ? QString::fromUtf8(satchelLicense.readAll())
                                           : QStringLiteral("License text could not be loaded.");
    engine.rootContext()->setContextProperty("satchelLicenseText", satchelLicenseText);
    QFile fontLicense(":/qt/qml/Satchel/assets/fonts/OFL.txt");
    const QString fontLicenseText = fontLicense.open(QIODevice::ReadOnly)
                                        ? QString::fromUtf8(fontLicense.readAll())
                                        : QStringLiteral("License text could not be loaded.");
    engine.rootContext()->setContextProperty("fontLicenseText", fontLicenseText);
    QVariantList licenseNotices;
    QDirIterator licenseFiles(":/qt/qml/Satchel/assets/licenses", {"*.txt"}, QDir::Files,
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
    engine.rootContext()->setContextProperty("gameLaunchController", &gameLaunchController);
    engine.rootContext()->setContextProperty("dependencyController", &dependencyController);
    engine.rootContext()->setContextProperty("modController", &modController);
    engine.rootContext()->setContextProperty("modFileController", &modFileController);
    engine.rootContext()->setContextProperty("browseController", &browseController);
    engine.rootContext()->setContextProperty("nexusModsController", &nexusModsController);
    engine.rootContext()->setContextProperty("saveManagerController", &saveManagerController);
    engine.rootContext()->setContextProperty("conflictController", &conflictController);
    engine.rootContext()->setContextProperty("exceptionReporterController",
                                             &exceptionReporterController);
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Satchel", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;
    auto* mainWindow = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    nxmLinkServer.attach(&nexusModsController, mainWindow);
    if (!initialNxmUrl.isEmpty())
        QTimer::singleShot(0, &app, [&nexusModsController, initialNxmUrl] {
            nexusModsController.handleNxmUrl(initialNxmUrl);
        });

    runVisualReviewCaptures(app, engine, nexusModsController);
    return app.exec();
}
