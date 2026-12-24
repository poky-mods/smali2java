#include "s2j/converter.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "s2j/parser.hpp"

namespace fs = std::filesystem;

namespace s2j {

bool Smali2Java::parseAndStore(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        diag_.error(path, 0, "cannot open input file");
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    ClassDecl cls;
    if (!parseSmali(ss.str(), path, cls, diag_)) return false;
    hierarchy_.add(cls);
    classes_.push_back(std::move(cls));
    stats_.files++;
    stats_.classes++;
    return true;
}

bool Smali2Java::emitClass(const ClassDecl& cls, const std::string& outPath) {
    Decompiler dec(&hierarchy_);
    ClassDecl copy = cls;
    dec.decompile(copy, diag_, &stats_);
    JavaWriter writer(&hierarchy_);
    std::string java = writer.write(copy);
    fs::path p(outPath);
    if (p.has_parent_path()) {
        std::error_code ec;
        fs::create_directories(p.parent_path(), ec);
    }
    std::ofstream out(outPath, std::ios::binary | std::ios::trunc);
    if (!out) {
        diag_.error(cls.fileName, 0, "cannot write output file: " + outPath);
        return false;
    }
    out << java;
    return true;
}

bool Smali2Java::convertFile(const std::string& inPath, const std::string& outPath) {
    diag_.clear();
    stats_ = Stats{};
    classes_.clear();
    if (!parseAndStore(inPath)) return false;
    return emitClass(classes_.back(), outPath);
}

bool Smali2Java::convertText(const std::string& text, const std::string& sourceName,
                             std::string& out) {
    diag_.clear();
    stats_ = Stats{};
    classes_.clear();
    ClassDecl cls;
    if (!parseSmali(text, sourceName, cls, diag_)) return false;
    hierarchy_.add(cls);
    stats_.files++;
    stats_.classes++;
    classes_.push_back(cls);
    Decompiler dec(&hierarchy_);
    ClassDecl copy = cls;
    dec.decompile(copy, diag_, &stats_);
    JavaWriter writer(&hierarchy_);
    out = writer.write(copy);
    return true;
}

bool Smali2Java::convertDirectory(const std::string& inDir, const std::string& outDir) {
    diag_.clear();
    stats_ = Stats{};
    classes_.clear();
    std::vector<fs::path> inputs;
    std::error_code ec;
    for (const auto& entry : fs::recursive_directory_iterator(inDir, ec)) {
        if (entry.is_regular_file() && entry.path().extension() == ".smali") {
            inputs.push_back(entry.path());
        }
    }
    std::sort(inputs.begin(), inputs.end());
    // First pass: parse every class to build the project-wide hierarchy.
    size_t parseErrors = 0;
    for (size_t i = 0; i < inputs.size(); ++i) {
        if (!parseAndStore(inputs[i].string())) parseErrors++;
        if (options_.verbose && ((i + 1) % 100 == 0 || i + 1 == inputs.size())) {
            std::fprintf(stderr, "[parse] %zu/%zu\n", i + 1, inputs.size());
            std::fflush(stderr);
        }
    }
    if (options_.verbose) {
        std::fprintf(stderr, "s2j: parsed %zu classes (%zu errors)\n", classes_.size(), parseErrors);
        std::fflush(stderr);
    }
    // Second pass: decompile and write Java sources.
    size_t writeErrors = 0;
    const size_t total = classes_.size();
    for (size_t idx = 0; idx < total; ++idx) {
        const ClassDecl& cls = classes_[idx];
        if (options_.verbose) {
            std::fprintf(stderr, "[decompile] %zu/%zu %s (%zu methods)\n",
                         idx + 1, total, cls.fileName.c_str(), cls.methods.size());
            std::fflush(stderr);
        }
        const size_t failedBefore = stats_.failedMethods;
        std::string desc = cls.desc;
        std::string rel;
        if (desc.size() >= 2 && desc[0] == 'L') {
            size_t slash = desc.rfind('/');
            if (slash != std::string::npos) rel = desc.substr(1, slash) + "/";
            std::string simple = (slash == std::string::npos) ? desc.substr(1, desc.size() - 2)
                                                             : desc.substr(slash + 1, desc.size() - slash - 2);
            rel += simple + ".java";
        } else {
            rel = "Unknown.java";
        }
        if (!emitClass(cls, (fs::path(outDir) / rel).string())) writeErrors++;
        if (options_.verbose && stats_.failedMethods > failedBefore) {
            std::fprintf(stderr, "[unhandled] %s: %zu method(s) failed\n",
                         cls.fileName.c_str(), stats_.failedMethods - failedBefore);
            std::fflush(stderr);
        }
    }
    stats_.warnings = diag_.warnings();
    if (options_.writeDiagnostics) {
        std::fprintf(stderr, "s2j: %zu files, %zu methods decompiled, %zu failed, %zu warnings, %zu errors\n",
                     stats_.files, stats_.decompiledMethods, stats_.failedMethods,
                     diag_.warnings(), diag_.errors());
        if (options_.verbose) {
            size_t shown = 0;
            for (const auto& d : diag_.all()) {
                if (shown++ >= 40) break;
                std::fprintf(stderr, "  [%s] %s:%d: %s\n",
                             d.level == Diagnostic::Error ? "error" : "warn",
                             d.file.c_str(), d.line, d.message.c_str());
            }
        }
    }
    return parseErrors == 0 && writeErrors == 0 && stats_.failedMethods == 0;
}

}  // namespace s2j
