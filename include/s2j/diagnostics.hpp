#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace s2j {

struct Diagnostic {
    enum Level { Warning, Error, Note };
    Level level = Warning;
    std::string file;
    int line = 0;
    std::string message;
};

struct Stats {
    size_t files = 0;
    size_t classes = 0;
    size_t methods = 0;
    size_t decompiledMethods = 0;
    size_t abstractMethods = 0;
    size_t instructions = 0;
    size_t failedMethods = 0;
    size_t warnings = 0;
    size_t gotos = 0;
};

class Diagnostics {
public:
    void add(Diagnostic::Level level, const std::string& file, int line, const std::string& msg);
    void warn(const std::string& file, int line, const std::string& msg) {
        add(Diagnostic::Warning, file, line, msg);
    }
    void error(const std::string& file, int line, const std::string& msg) {
        add(Diagnostic::Error, file, line, msg);
    }
    const std::vector<Diagnostic>& all() const { return entries_; }
    size_t warnings() const { return warnCount_; }
    size_t errors() const { return errorCount_; }
    void clear();

private:
    std::vector<Diagnostic> entries_;
    size_t warnCount_ = 0;
    size_t errorCount_ = 0;
};

}  // namespace s2j
