#include "ExceptionReporter.h"
#include "../conflicts/ConflictScanner.h"
#include "Collectors.h"
#include "DiagnosticCorrelator.h"
#include <QSysInfo>
#include <QUuid>

namespace diagnostics {
Session ExceptionReporter::collect(const Context& context) {
    Session session;
    session.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    session.platform = QSysInfo::productType();
    session.gamePath = context.gamePath;
    session.generatedAt = QDateTime::currentDateTimeUtc();
    session.snapshot = ConflictScanner::scan(context.gamePath);
    LmlLogCollector lml;
    WindowsDiagnosticCollector windows;
    ProtonDiagnosticCollector proton;
    QList<const DiagnosticCollector*> collectors{&lml, &windows};
#ifdef Q_OS_LINUX
    constexpr bool runningOnLinux = true;
#else
    constexpr bool runningOnLinux = false;
#endif
    if (runningOnLinux || !context.protonLogs.isEmpty() || !context.protonLogDir.isEmpty() ||
        !context.protonCrashDir.isEmpty())
        collectors.append(&proton);
    for (const auto* collector : collectors) {
        const auto result = collector->collect(context);
        session.artifacts.append(result.artifacts);
        session.events.append(result.events);
        session.warnings.append(result.warnings);
    }
    correlate(session);
    return session;
}
} // namespace diagnostics
