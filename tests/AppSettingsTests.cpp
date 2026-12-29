#include <QtTest>

#include "../src/app/game/AppSettings.h"

#include "FakeSecretStore.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QTemporaryDir>

class AppSettingsTests final : public QObject {
    Q_OBJECT

  private:
    QTemporaryDir m_configHome;
    QByteArray m_previousXdgConfigHome;
    bool m_hadXdgConfigHome = false;

    QString expectedPath() const {
#ifdef Q_OS_WIN
        // QStandardPaths ignores XDG_CONFIG_HOME on Windows; AppConfigLocation is
        // %LOCALAPPDATA%/<organization>/<application> (organization is unset here).
        const QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
        if (!localAppData.isEmpty())
            return QDir(localAppData).filePath(QStringLiteral("Satchel/satchel.ini"));
#endif
        return QDir(m_configHome.path()).filePath(QStringLiteral("Satchel/satchel.ini"));
    }

    QString legacyPath() const {
        return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("satchel.ini"));
    }

    void writeGamePath(const QString& path, const QString& gamePath) {
        QSettings settings(path, QSettings::IniFormat);
        settings.setValue(QStringLiteral("Game/path"), gamePath);
        settings.sync();
        QVERIFY(settings.status() == QSettings::NoError);
        QVERIFY(QFileInfo::exists(path));
    }

  private slots:
    void initTestCase() {
        QVERIFY(m_configHome.isValid());
        m_previousXdgConfigHome = qgetenv("XDG_CONFIG_HOME");
        m_hadXdgConfigHome = !m_previousXdgConfigHome.isNull();
        qputenv("XDG_CONFIG_HOME", m_configHome.path().toUtf8());
        QCoreApplication::setApplicationName(QStringLiteral("Satchel"));
    }

    void cleanupTestCase() {
        if (m_hadXdgConfigHome)
            qputenv("XDG_CONFIG_HOME", m_previousXdgConfigHome);
        else
            qunsetenv("XDG_CONFIG_HOME");
    }

    void defaultPathLivesInConfigFolderAndPersists() {
        const QString path = AppSettings::defaultFilePath();
        QCOMPARE(QDir::fromNativeSeparators(path), QDir::fromNativeSeparators(expectedPath()));
        QVERIFY(!QDir::fromNativeSeparators(path).startsWith(
            QDir::fromNativeSeparators(QCoreApplication::applicationDirPath())));
        QVERIFY(QDir().exists(QFileInfo(path).absolutePath()));

        AppSettings settings(path);
        QString error;
        QVERIFY(settings.saveGamePath(QStringLiteral("/games/RDR2"), &error));
        QVERIFY(error.isEmpty());
        QCOMPARE(AppSettings(path).gamePath(), QStringLiteral("/games/RDR2"));

        const QString databasePath = AppSettings::defaultDatabaseFilePath();
        const QString expectedDatabase =
            QFileInfo(path).absoluteDir().filePath(QStringLiteral("satchel.sqlite"));
        QCOMPARE(QDir::fromNativeSeparators(databasePath),
                 QDir::fromNativeSeparators(expectedDatabase));
    }

    void legacySettingsBesideExecutableAreMigrated() {
        const QString legacy = legacyPath();
        if (QFileInfo::exists(legacy))
            QSKIP("A satchel.ini already sits beside the test executable.");

        writeGamePath(legacy, QStringLiteral("/legacy/game"));
        QFile::remove(expectedPath());
        QVERIFY(!QFileInfo::exists(expectedPath()));

        const QString path = AppSettings::defaultFilePath();
        QVERIFY(QFile::remove(legacy));
        QCOMPARE(QDir::fromNativeSeparators(path), QDir::fromNativeSeparators(expectedPath()));
        QCOMPARE(AppSettings(path).gamePath(), QStringLiteral("/legacy/game"));
    }

    void existingConfigSettingsAreNotOverwrittenByLegacy() {
        const QString legacy = legacyPath();
        if (QFileInfo::exists(legacy))
            QSKIP("A satchel.ini already sits beside the test executable.");

        writeGamePath(legacy, QStringLiteral("/legacy/other-game"));

        const QString path = AppSettings::defaultFilePath();
        QVERIFY(QFile::remove(legacy));
        QCOMPARE(QDir::fromNativeSeparators(path), QDir::fromNativeSeparators(expectedPath()));
        QCOMPARE(AppSettings(path).gamePath(), QStringLiteral("/legacy/game"));
    }

    void nexusApiKeyRoundTripsAndClears() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString path = QDir(root.path()).filePath(QStringLiteral("satchel.ini"));
        FakeSecretStore secretStore;

        AppSettings settings(path, &secretStore);
        QVERIFY(settings.nexusApiKey().isEmpty());

        QString error;
        QVERIFY(settings.saveNexusApiKey(QStringLiteral("  secret-key  "), &error));
        QVERIFY(error.isEmpty());
        QCOMPARE(AppSettings(path, &secretStore).nexusApiKey(), QStringLiteral("secret-key"));
        QCOMPARE(secretStore.values.value(SecretKeys::nexusApiKey()),
                 QStringLiteral("secret-key"));
        QVERIFY(!QSettings(path, QSettings::IniFormat)
                     .contains(QStringLiteral("Nexus/apiKey")));

        QVERIFY(settings.clearNexusApiKey(&error));
        QVERIFY(error.isEmpty());
        QVERIFY(AppSettings(path, &secretStore).nexusApiKey().isEmpty());

        QVERIFY(settings.saveNexusApiKey(QStringLiteral("another-key"), &error));
        QVERIFY(settings.saveNexusApiKey(QString{}, &error));
        QVERIFY(AppSettings(path, &secretStore).nexusApiKey().isEmpty());
    }

    void nexusApiKeyReportsKeychainFailure() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString path = QDir(root.path()).filePath(QStringLiteral("satchel.ini"));
        FakeSecretStore secretStore;
        secretStore.failWrites = true;
        AppSettings settings(path, &secretStore);

        QString error;
        QVERIFY(!settings.saveNexusApiKey(QStringLiteral("secret-key"), &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(settings.nexusApiKey().isEmpty());

        secretStore.failWrites = false;
        QVERIFY(settings.saveNexusApiKey(QStringLiteral("secret-key"), &error));
        secretStore.failRemoves = true;
        QVERIFY(!settings.clearNexusApiKey(&error));
        QVERIFY(!error.isEmpty());
        QCOMPARE(settings.nexusApiKey(), QStringLiteral("secret-key"));
    }
};

QTEST_GUILESS_MAIN(AppSettingsTests)
#include "AppSettingsTests.moc"
