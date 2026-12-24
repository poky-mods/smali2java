#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

#include "s2j/ast.hpp"
#include "s2j/descriptor.hpp"

namespace s2j {

class ClassHierarchy {
public:
    void add(const ClassDecl& cls);
    bool isSubtype(const std::string& subDesc, const std::string& superDesc) const;
    std::string commonSuper(const std::string& a, const std::string& b) const;
    size_t size() const { return supers_.size(); }

private:
    std::map<std::string, std::string> supers_;
    std::map<std::string, std::vector<std::string>> interfaces_;
};

enum class TyKind { Unknown, Int, Boolean, Byte, Short, Char, Long, Float, Double, Null, Ref };

struct TypeVal {
    TyKind kind = TyKind::Unknown;
    std::string desc;  // for Ref

    bool valid() const { return kind != TyKind::Unknown; }
    bool isReference() const { return kind == TyKind::Ref || kind == TyKind::Null; }
    bool isIntegral() const {
        return kind == TyKind::Int || kind == TyKind::Boolean || kind == TyKind::Byte ||
               kind == TyKind::Short || kind == TyKind::Char;
    }
    std::string descriptor() const;
};

TypeVal typeFromDescriptor(const std::string& desc);
TypeVal mergeType(const TypeVal& a, const TypeVal& b, const ClassHierarchy* hier = nullptr);
TypeVal unifyType(const TypeVal& a, const TypeVal& b, const ClassHierarchy* hier = nullptr);

}  // namespace s2j
