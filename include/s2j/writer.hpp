#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

#include "s2j/ast.hpp"
#include "s2j/expr.hpp"
#include "s2j/types.hpp"

namespace s2j {

class JavaWriter : public TypeFormatter {
public:
    explicit JavaWriter(const ClassHierarchy* hierarchy = nullptr) : hierarchy_(hierarchy) {}

    // Render a decompiled class as Java source.
    std::string write(const ClassDecl& cls);

    // TypeFormatter implementation
    std::string type(const std::string& desc) const override;
    std::string className(const std::string& desc) const override;

private:
    void collectTypes(const ClassDecl& cls);
    void collectExprTypes(const ExprPtr& e);
    void collectStmtTypes(const StmtPtr& s);
    void collectAnnotation(const Annotation& a);
    void buildImports(const std::string& pkg);
    std::string qualify(const std::string& desc) const;

    const ClassHierarchy* hierarchy_;
    std::string pkg_;
    std::set<std::string> allTypes_;      // object descriptors
    std::set<std::string> imports_;       // object descriptors
    std::map<std::string, std::string> simpleToDesc_;
    std::map<std::string, std::string> qualifiedTypes_;  // descriptor -> rendered name
};

}  // namespace s2j
