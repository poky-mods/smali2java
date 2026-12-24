#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <system_error>
#include <string>
#include <vector>

#include "s2j/converter.hpp"

static void usage(const char* prog) {
    std::fprintf(stderr,
                 "Usage: %s [options] <input.smali|input_dir> <output.java|output_dir>\n"
                 "Options:\n"
                 "  -v, --verbose   print detailed diagnostics\n"
                 "  -q, --quiet     suppress summary diagnostics\n"
                 "  -h, --help      show this help\n",
                 prog);
}

int main(int argc, char** argv) {
    s2j::Smali2Java::Options opts;
    std::vector<std::string> pos;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "-v" || a == "--verbose") opts.verbose = true;
        else if (a == "-q" || a == "--quiet") opts.writeDiagnostics = false;
        else if (a == "-h" || a == "--help") { usage(argv[0]); return 0; }
        else pos.push_back(a);
    }
    if (pos.size() != 2) {
        usage(argv[0]);
        return 2;
    }
    s2j::Smali2Java conv(opts);
    bool ok = false;
    std::error_code ec;
    if (std::filesystem::is_directory(pos[0], ec)) {
        ok = conv.convertDirectory(pos[0], pos[1]);
    } else {
        ok = conv.convertFile(pos[0], pos[1]);
    }
    return ok ? 0 : 1;
}
