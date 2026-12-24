#pragma once

#include <memory>
#include <string>
#include <vector>

#include "s2j/expr.hpp"

namespace s2j {

struct Stmt;
using StmtPtr = std::shared_ptr<Stmt>;

enum class StmtKind {
    Block,
    ExprStmt,
    LocalDecl,
    Assign,
    If,
    While,
    DoWhile,
    Switch,
    Try,
    Return,
    Throw,
    Break,
    Continue,
    Label,
    Comment,
    Empty,
    Synchronized
};

struct CatchClause {
    std::string type;   // descriptor
    std::string var;    // catch variable name
    std::vector<StmtPtr> body;
};

struct SwitchCase {
    bool isDefault = false;
    std::vector<int64_t> keys;
    std::vector<StmtPtr> body;
};

struct Stmt {
    StmtKind kind = StmtKind::Empty;
    ExprPtr expr;       // ExprStmt / Assign lhs / If cond / While cond / Return value / Throw value / Switch expr
    ExprPtr rhs;        // Assign rhs / LocalDecl init
    std::string desc;   // LocalDecl type descriptor
    std::string name;   // LocalDecl variable name / Label name
    std::string text;   // Comment text
    std::vector<StmtPtr> body;       // Block body / If then / Loop body / Try body
    std::vector<StmtPtr> elseBody;   // If else
    std::vector<SwitchCase> cases;   // Switch
    std::vector<CatchClause> catches; // Try
    std::vector<StmtPtr> finallyBody; // Try finally
    std::string label;               // Label / Break / Continue target
    int beginInsn = -1;              // source instruction span (for try/catch wrapping)
    int endInsn = -1;
};

inline StmtPtr makeStmt(StmtKind k) {
    auto s = std::make_shared<Stmt>();
    s->kind = k;
    return s;
}

inline StmtPtr makeComment(const std::string& text) {
    auto s = makeStmt(StmtKind::Comment);
    s->text = text;
    return s;
}

inline StmtPtr makeAssign(ExprPtr lhs, ExprPtr rhs, int begin = -1, int end = -1) {
    auto s = makeStmt(StmtKind::Assign);
    s->expr = std::move(lhs);
    s->rhs = std::move(rhs);
    s->beginInsn = begin;
    s->endInsn = end;
    return s;
}

inline StmtPtr makeExprStmt(ExprPtr e, int begin = -1, int end = -1) {
    auto s = makeStmt(StmtKind::ExprStmt);
    s->expr = std::move(e);
    s->beginInsn = begin;
    s->endInsn = end;
    return s;
}

void writeStmt(const StmtPtr& s, const TypeFormatter& fmt, std::string& out, int indent);
void writeStmts(const std::vector<StmtPtr>& stmts, const TypeFormatter& fmt, std::string& out, int indent);

}  // namespace s2j
