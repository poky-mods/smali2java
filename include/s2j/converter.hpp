#pragma once

#include <string>
#include <vector>

#include "s2j/ast.hpp"
#include "s2j/decompiler.hpp"
#include "s2j/diagnostics.hpp"
#include "s2j/types.hpp"
#include "s2j/writer.hpp"

namespace s2j {

class Smali2Java {
public:
    struct Options {
        bool verbose = false;
        bool overwrite = true;
        bool writeDiagnostics = true;
    };

    Smali2Java() = default;
    explicit Smali2Java(Options opts) : options_(std::move(opts)) {}

    // Convert a single .smali file to a .java file. Returns true on success.
    bool convertFile(const std::string& inPath, const std::string& outPath);

    // Decompile in-memory smali text into Java source. Returns true on success.
    bool convertText(const std::string& text, const std::string& sourceName, std::string& out);

    // Recursively convert all .smali files in inDir into mirrored package paths under outDir.
    bool convertDirectory(const std::string& inDir, const std::string& outDir);

    const Diagnostics& diagnostics() const { return diag_; }
    const Stats& stats() const { return stats_; }
    const ClassHierarchy& hierarchy() const { return hierarchy_; }

private:
    bool parseAndStore(const std::string& path);
    bool emitClass(const ClassDecl& cls, const std::string& outPath);

    Options options_;
    Diagnostics diag_;
    Stats stats_;
    ClassHierarchy hierarchy_;
    std::vector<ClassDecl> classes_;
};

}  // namespace s2j
