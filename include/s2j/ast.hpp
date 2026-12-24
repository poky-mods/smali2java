#pragma once

#include <string>
#include <utility>
#include <vector>

#include "s2j/ir.hpp"
#include "s2j/stmt.hpp"

namespace s2j {

struct AnnotationValue {
    enum Kind { String, Number, Bool, Type, Enum, Array, SubAnnotation, Raw, Null };
    Kind kind = Null;
    std::string text;
    std::vector<std::pair<std::string, AnnotationValue>> fields;  // SubAnnotation
    std::vector<AnnotationValue> elements;                        // Array
};

struct Annotation {
    std::string visibility;
    std::string type;  // descriptor
    std::vector<std::pair<std::string, AnnotationValue>> values;
};

struct FieldDecl {
    std::vector<std::string> flags;
    std::string name;
    std::string desc;
    std::string init;  // optional raw constant initializer
    std::vector<Annotation> annotations;
};

struct MethodDecl {
    std::vector<std::string> flags;
    std::string name;
    std::vector<std::string> params;
    std::string ret;
    std::vector<Annotation> annotations;
    MethodIR ir;
    std::vector<StmtPtr> body;
    bool hasBody = false;
    bool decompiled = false;
    std::string error;
};

struct ClassDecl {
    std::vector<std::string> flags;
    std::string desc;
    std::string superDesc;
    std::string source;
    std::string fileName;
    std::vector<std::string> interfaces;
    std::vector<FieldDecl> fields;
    std::vector<MethodDecl> methods;
    std::vector<Annotation> annotations;
};

inline bool hasFlag(const std::vector<std::string>& flags, const std::string& f) {
    for (const auto& x : flags) if (x == f) return true;
    return false;
}

}  // namespace s2j
