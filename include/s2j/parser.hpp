#pragma once

#include <string>

#include "s2j/ast.hpp"
#include "s2j/diagnostics.hpp"

namespace s2j {

// Parse a complete .smali file from text.
bool parseSmali(const std::string& text, const std::string& sourceName,
                ClassDecl& out, Diagnostics& diag);

// Tokenize a single line into whitespace-separated tokens, respecting quotes and escapes.
std::vector<std::string> tokenizeLine(const std::string& line);

}  // namespace s2j
