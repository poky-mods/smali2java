#pragma once

#include "s2j/ast.hpp"
#include "s2j/diagnostics.hpp"
#include "s2j/types.hpp"

namespace s2j {

class Decompiler {
public:
    explicit Decompiler(const ClassHierarchy* hierarchy = nullptr) : hierarchy_(hierarchy) {}

    // Decompile all methods of a parsed class into Java statement trees.
    bool decompile(ClassDecl& cls, Diagnostics& diag, Stats* stats = nullptr);

private:
    const ClassHierarchy* hierarchy_;
};

}  // namespace s2j
