#include "s2j/diagnostics.hpp"

namespace s2j {

void Diagnostics::add(Diagnostic::Level level, const std::string& file, int line,
                      const std::string& msg) {
    Diagnostic d;
    d.level = level;
    d.file = file;
    d.line = line;
    d.message = msg;
    entries_.push_back(std::move(d));
    if (level == Diagnostic::Error) errorCount_++;
    else if (level == Diagnostic::Warning) warnCount_++;
}

void Diagnostics::clear() {
    entries_.clear();
    warnCount_ = 0;
    errorCount_ = 0;
}

}  // namespace s2j
