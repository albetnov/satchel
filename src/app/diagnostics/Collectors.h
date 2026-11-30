#pragma once
#include "DiagnosticCollector.h"

namespace diagnostics {
class LmlLogCollector final : public DiagnosticCollector {
  public:
    CollectionResult collect(const Context& context) const override;
};
class ProtonDiagnosticCollector final : public DiagnosticCollector {
  public:
    CollectionResult collect(const Context& context) const override;
};
class ScriptHookDiagnosticCollector final : public DiagnosticCollector {
  public:
    CollectionResult collect(const Context& context) const override;
};
class WindowsDiagnosticCollector final : public DiagnosticCollector {
  public:
    CollectionResult collect(const Context& context) const override;
};
} // namespace diagnostics
