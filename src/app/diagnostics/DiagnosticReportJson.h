#pragma once
#include "DiagnosticTypes.h"
#include <QByteArray>
namespace diagnostics {
QByteArray reportJson(const Session& session);
}
