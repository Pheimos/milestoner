#include "core/system_monotonic_clock.h"
#include "core/system_wall_clock.h"
#include "storage/database.h"
#include "storage/logging.h"
#include "storage/migrations.h"
#include "ui/color_scheme.h"
#include "ui/main_window.h"
#include "ui/portal_color_scheme_source.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QStandardPaths>
#include <QString>

#include <optional>

using milestoner::storage::lcStorage;

int main(int argc, char *argv[])
{
    // The installed Qt would send messages to the systemd journal when there is no
    // terminal; the log of this application always goes to standard error.
    qputenv("QT_FORCE_STDERR_LOGGING", "1");

    QApplication app(argc, argv);
    // No organisation name: the data location is ~/.local/share/milestoner.
    QCoreApplication::setApplicationName(QStringLiteral("milestoner"));

    // The desktop's dark or light preference, before any window is built; the source
    // lives until main returns, so changes are followed while the application runs.
    milestoner::ui::PortalColorSchemeSource colorSchemeSource;
    milestoner::ui::followColorScheme(colorSchemeSource, milestoner::ui::requestColorScheme);

    QCommandLineParser parser;
    parser.addHelpOption();
    const QCommandLineOption databaseOption(
        QStringLiteral("database"),
        QStringLiteral("Use this database file instead of the default one."),
        QStringLiteral("path"));
    parser.addOption(databaseOption);
    parser.process(app);

    // An empty value is refused before anything is resolved, created or opened:
    // once the path is made absolute it can no longer be told from a real one.
    if (parser.isSet(databaseOption) && parser.value(databaseOption).isEmpty()) {
        qCCritical(lcStorage) << "start-up failed: --database was given an empty path";
        return 1;
    }

    // The one place where the default data location is resolved.
    QString path;
    if (parser.isSet(databaseOption)) {
        path = parser.value(databaseOption);
    } else {
        const QString dataLocation =
            QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (dataLocation.isEmpty()) {
            qCCritical(lcStorage)
                << "start-up failed: no application data location could be determined";
            return 1;
        }
        path = dataLocation + QStringLiteral("/milestoner.sqlite");
    }
    const QFileInfo fileInfo(path);
    path = fileInfo.absoluteFilePath();

    const QString directory = fileInfo.absolutePath();
    if (!QDir().mkpath(directory)) {
        qCCritical(lcStorage).noquote()
            << "start-up failed for database" << path << ": the directory" << directory
            << "could not be created";
        return 1;
    }

    const QString connectionName = QStringLiteral("milestoner");
    int exitCode = 1;
    {
        QSqlDatabase db = milestoner::storage::openDatabase(path, connectionName);
        if (!db.isOpen()) {
            // The connection has already been removed by openDatabase.
            qCCritical(lcStorage).noquote()
                << "start-up failed for database" << path << ": the database could not be opened";
            return 1;
        }

        std::optional<int> version;
        if (!milestoner::storage::applyMigrations(db)) {
            qCCritical(lcStorage).noquote()
                << "start-up failed for database" << path
                << ": the migrations could not be applied";
        } else if (!(version = milestoner::storage::schemaVersion(db))) {
            qCCritical(lcStorage).noquote()
                << "start-up failed for database" << path
                << ": the schema version could not be read";
        } else {
            qCInfo(lcStorage).noquote()
                << QStringLiteral("milestoner started: database %1, schema version %2")
                       .arg(path)
                       .arg(*version);

            const milestoner::core::SystemWallClock wallClock;
            const milestoner::core::SystemMonotonicClock monotonicClock;
            milestoner::ui::MainWindow window(db, wallClock, monotonicClock);
            window.show();
            exitCode = QApplication::exec();
        }
    }
    milestoner::storage::closeDatabase(connectionName);
    return exitCode;
}
