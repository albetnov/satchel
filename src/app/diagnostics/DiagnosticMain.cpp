#include "DiagnosticMain.h"
#include "DiagnosticReportJson.h"
#include "ExceptionReporter.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <QTextStream>

int runDiagnosticReport(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QTextStream err(stderr);
    const auto args = app.arguments();
    if (args.size() < 3 || !QFileInfo(args.at(2)).isDir() || QFileInfo(args.at(2)).isSymLink()) {
        err << "Usage: rdr2-mod-manager --diagnostic-report <game-directory> [--lml-log <path>] "
               "[--proton-log <path>] [--crash-file <path>] [--proton-log-dir <path>] "
               "[--proton-crash-dir <path>]\n";
        return 2;
    }
    diagnostics::Context context;
    context.gamePath = args.at(2);
    for (qsizetype i = 3; i < args.size(); i += 2) {
        if (i + 1 >= args.size()) {
            err << "Missing option value.\n";
            return 2;
        }
        const auto& option = args.at(i);
        const auto& value = args.at(i + 1);
        if (option == "--lml-log")
            context.lmlLogs.append(value);
        else if (option == "--proton-log")
            context.protonLogs.append(value);
        else if (option == "--crash-file")
            context.crashFiles.append(value);
        else if (option == "--proton-log-dir")
            context.protonLogDir = value;
        else if (option == "--proton-crash-dir")
            context.protonCrashDir = value;
        else {
            err << "Unknown option: " << option << '\n';
            return 2;
        }
    }
    const auto session = diagnostics::ExceptionReporter::collect(context);
    for (const auto& warning : session.snapshot.warnings) {
        if (warning.category == "INVALID_DIRECTORY") {
            err << "Invalid game directory.\n";
            return 1;
        }
    }
    for (const auto& warning : session.warnings)
        err << warning << '\n';
    QTextStream out(stdout);
    out << diagnostics::reportJson(session);
    return 0;
}
