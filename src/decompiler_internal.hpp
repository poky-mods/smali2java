#pragma once

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "s2j/ast.hpp"
#include "s2j/cfg.hpp"
#include "s2j/diagnostics.hpp"
#include "s2j/expr.hpp"
#include "s2j/stmt.hpp"
#include "s2j/types.hpp"

namespace s2j {

// Normalize common Dalvik idiom sequences into single pseudo-instructions.
void normalizeIR(MethodIR& ir);

int insnDefReg(const Insn& ins);
std::vector<int> insnSrcRegs(const Insn& ins);
bool insnHasEffect(const Insn& ins);

struct Web {
    int id = -1;
    int reg = -1;
    std::string name;
    std::string desc;       // declared Java type descriptor
    TypeVal type;
    std::vector<int> defs;  // instruction indices (or negative pseudo-def ids)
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
    std::set<int> exits;      // blocks outside body reachable from body
    int follow = -1;          // primary exit block
};

struct MethodContext {
    ClassDecl* cls = nullptr;
    MethodDecl* method = nullptr;
    MethodIR* ir = nullptr;
    CFG cfg;
    Diagnostics* diag = nullptr;
    const ClassHierarchy* hierarchy = nullptr;
    std::string fileName;

    std::vector<int> defReg;             // indexed by insn index
    std::vector<Web> webs;
    std::vector<int> defToWeb;           // insn index -> web id
    std::map<int, int> paramPseudoDef;   // reg -> pseudo def id (-1 - reg)
    std::map<int, int> webOfRegAt;       // pseudo def -> web
    std::map<std::string, int> catchVarWeb;  // handler insn index -> web id
    std::map<int, std::string> catchVarName; // handler insn index -> var name

    std::vector<std::vector<StmtPtr>> blockStmts;
    std::vector<bool> blockEmitted;
    std::map<int, std::string> castHint; // insn index -> cast type

    std::map<int, LoopInfo> loops;
    std::vector<int> loopStack;          // active loop headers during structuring

    // Helpers
    int regWeb(int defId) const;
    std::string varOf(int reg, int insnIdx) const;
    std::string typeName(const std::string& desc) const;
    ExprPtr resolveReg(int reg, int useIdx,
                       std::map<int, PendingVal>& pending,
                       const std::set<int>& sideEffectPositions,
                       bool& needMaterialize);
};

// Analysis passes
void buildWebs(MethodContext& ctx);
void inferTypes(MethodContext& ctx);
void recoverBlockExpressions(MethodContext& ctx, int blockId);

// Structuring passes
void structureMethod(MethodContext& ctx);

}  // namespace s2j
