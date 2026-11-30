#pragma once

#include "DiagnosticTypes.h"
#include <QStringList>

namespace diagnostics {
QList<ScriptHookIncident> parseScriptHookIncidents(const QStringList& lines);
TraceExcerpt recentScriptHookTrace(const QStringList& lines, const QString& source);
} // namespace diagnostics
