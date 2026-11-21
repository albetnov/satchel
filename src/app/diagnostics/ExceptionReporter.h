#pragma once
#include "DiagnosticTypes.h"
namespace diagnostics {
class ExceptionReporter final {
  public:
    static Session collect(const Context& context);
};
} // namespace diagnostics
