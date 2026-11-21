#pragma once
#include "DiagnosticTypes.h"

namespace diagnostics {
struct CollectionResult {
    QList<Artifact> artifacts;
    QList<Event> events;
    QStringList warnings;
};
class DiagnosticCollector {
  public:
    virtual ~DiagnosticCollector() = default;
    virtual CollectionResult collect(const Context& context) const = 0;
};
} // namespace diagnostics
