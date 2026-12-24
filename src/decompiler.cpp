#include "s2j/decompiler.hpp"

#include <cstdio>
#include <set>

#include "analysis.hpp"
#include "s2j/cfg.hpp"
#include "s2j/opcodes.hpp"

namespace s2j {

namespace {

void collectExprVars(const ExprPtr& e, std::set<std::string>& names) {
    if (!e) return;
    if (e->kind == ExprKind::Var) names.insert(e->name);
    collectExprVars(e->obj, names);
    collectExprVars(e->lhs, names);
    collectExprVars(e->rhs, names);
    collectExprVars(e->cond, names);
    for (const auto& a : e->args) collectExprVars(a, names);
    for (const auto& d : e->dims) collectExprVars(d, names);
}

void collectStmtVars(const StmtPtr& s, std::set<std::string>& names) {
    if (!s) return;
    collectExprVars(s->expr, names);
    collectExprVars(s->rhs, names);
    for (const auto& c : s->body) collectStmtVars(c, names);
    for (const auto& c : s->elseBody) collectStmtVars(c, names);
    for (const auto& c : s->finallyBody) collectStmtVars(c, names);
    for (const auto& c : s->cases) for (const auto& x : c.body) collectStmtVars(x, names);
    for (const auto& c : s->catches) for (const auto& x : c.body) collectStmtVars(x, names);
}

}  // namespace

bool Decompiler::decompile(ClassDecl& cls, Diagnostics& diag, Stats* stats) {
    for (auto& m : cls.methods) {
        if (hasFlag(m.flags, "abstract") || hasFlag(m.flags, "native")) {
            if (stats) stats->abstractMethods++;
            m.decompiled = true;
            continue;
        }
        if (stats) stats->methods++;
        try {
            MethodContext ctx;
            ctx.cls = &cls;
            ctx.method = &m;
            ctx.ir = &m.ir;
            ctx.diag = &diag;
            ctx.hierarchy = hierarchy_;
            ctx.fileName = cls.fileName;

            normalizeIR(*ctx.ir);
            ctx.cfg.build(*ctx.ir);
            ctx.blockStmts.resize(ctx.cfg.size());
            ctx.blockPending.resize(ctx.cfg.size());
            for (int i = 0; i < static_cast<int>(ctx.ir->insns.size()); ++i) {
                if (insnHasEffect(ctx.ir->insns[i])) ctx.sideEffectInsns.insert(i);
                if (stats) stats->instructions++;
            }
            buildWebs(ctx);
            inferTypes(ctx);
            detectLoops(ctx);
            for (int b : ctx.cfg.rpo()) recoverBlockExpressions(ctx, b);
            structureMethod(ctx);

            std::set<std::string> usedVars;
            for (const auto& s : m.body) collectStmtVars(s, usedVars);
            std::vector<StmtPtr> decls;
            std::set<std::string> declared;
            for (const auto& w : ctx.webs) {
                if (w.isParam || w.isThis || w.isCatch) continue;
                if (!usedVars.count(w.name) || declared.count(w.name)) continue;
                declared.insert(w.name);
                auto s = makeStmt(StmtKind::LocalDecl);
                s->desc = w.desc;
                s->name = w.name;
                decls.push_back(s);
            }
            if (!decls.empty()) {
                decls.insert(decls.end(), m.body.begin(), m.body.end());
                m.body = std::move(decls);
            }
            m.hasBody = true;
            m.decompiled = true;
            if (stats) stats->decompiledMethods++;
        } catch (const std::exception& ex) {
            m.error = ex.what();
            diag.error(cls.fileName, 0, "decompile " + m.name + ": " + m.error);
            std::fprintf(stderr, "[unhandled] %s::%s: %s\n",
                         cls.fileName.c_str(), m.name.c_str(), m.error.c_str());
            std::fflush(stderr);
            if (stats) stats->failedMethods++;
        }
    }
    return true;
}

}  // namespace s2j
