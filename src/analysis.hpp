#pragma once

#include "s2j/ast.hpp"
#include "s2j/cfg.hpp"
#include "s2j/diagnostics.hpp"
#include "s2j/expr.hpp"
#include "s2j/ir.hpp"
#include "s2j/stmt.hpp"
#include "s2j/types.hpp"

namespace s2j {

void normalizeIR(MethodIR& ir);
int insnDefReg(const Insn& ins);
std::vector<int> insnSrcRegs(const Insn& ins);
bool insnHasEffect(const Insn& ins);

struct Web {
    int id = -1;
    int reg = -1;
    std::string name;
    std::string desc;
    TypeVal type;
    std::vector<int> defs;
    bool isParam = false;
    bool isThis = false;
    bool isCatch = false;
    int paramIndex = -1;
};

struct PendingVal {
    ExprPtr expr;
    int defInsn = -1;
    bool hasEffect = false;
    bool materialized = false;
};

struct LoopInfo {
    int header = -1;
    std::set<int> body;
    std::set<int> latches;
    std::set<int> exits;
    int follow = -1;
};

struct MethodContext {
    ClassDecl* cls = nullptr;
    MethodDecl* method = nullptr;
    MethodIR* ir = nullptr;
    CFG cfg;
    Diagnostics* diag = nullptr;
    const ClassHierarchy* hierarchy = nullptr;
    std::string fileName;

    std::vector<int> defReg;
    std::vector<Web> webs;
    std::vector<int> defToWeb;
    std::vector<std::map<int, int>> regWebAt;
    std::map<int, int> paramPseudoDef;
    std::map<int, std::string> catchVarName;
    std::vector<std::vector<StmtPtr>> blockStmts;
    std::vector<std::map<int, PendingVal>> blockPending;
    std::map<int, std::string> castHint;
    std::map<int, LoopInfo> loops;
    std::vector<int> loopStack;
    std::set<int> sideEffectInsns;
    std::map<int, bool> inlineDef;

    std::string varOf(int reg, int insnIdx) const;
    ExprPtr resolveReg(int reg, int useIdx, std::map<int, PendingVal>& pending) const;
};

void buildWebs(MethodContext& ctx);
void inferTypes(MethodContext& ctx);
void detectLoops(MethodContext& ctx);
void recoverBlockExpressions(MethodContext& ctx, int blockId);
ExprPtr conditionExpr(MethodContext& ctx, int insnIdx, std::map<int, PendingVal>& pending);
ExprPtr switchExpr(MethodContext& ctx, int insnIdx, std::map<int, PendingVal>& pending);
void structureMethod(MethodContext& ctx);

}  // namespace s2j
