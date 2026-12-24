#include "analysis.hpp"

#include <algorithm>
#include <climits>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>
#include <tuple>
#include <vector>

#include "s2j/opcodes.hpp"

namespace s2j {

namespace {

bool isGotoOp(Op op) {
    return op == Op::Goto || op == Op::Goto16 || op == Op::Goto32;
}

const Insn& lastInsn(const MethodIR& ir, const Block& b) {
    return ir.insns[b.end - 1];
}

}  // namespace

class Structurer {
public:
    explicit Structurer(MethodContext& ctx) : ctx_(ctx) {}

    std::vector<StmtPtr> run() {
        std::vector<StmtPtr> body = chain(ctx_.cfg.entry(), -1);
        insertTries(body, 0, static_cast<int>(ctx_.ir->insns.size()));
        return body;
    }

private:
    using ChainKey = std::tuple<int, int, int, std::vector<int>>;

    MethodContext& ctx_;
    std::vector<int> activeLoopExits_;
    int depth_ = 0;
    long long budget_ = 10000000;  // guard against pathological CFG structuring
    static constexpr size_t kMaxCacheEntries = 100000;
    std::map<ChainKey, std::vector<StmtPtr>> chainCache_;
    std::set<ChainKey> chainInProgress_;
    std::set<const Stmt*> triedStmts_;

    void tick() {
        if (--budget_ < 0) {
            throw std::runtime_error(
                "structuring budget exceeded (blocks=" + std::to_string(ctx_.cfg.size()) +
                ", loops=" + std::to_string(ctx_.loops.size()) +
                ", cached=" + std::to_string(chainCache_.size()) +
                ", depth=" + std::to_string(depth_) + ")");
        }
    }

    ChainKey chainKey(int b, int follow) const {
        int loop = ctx_.loopStack.empty() ? -1 : ctx_.loopStack.back();
        return ChainKey(b, follow, loop, activeLoopExits_);
    }

    bool inEnclosingLoop(int b) const {
        return !ctx_.loopStack.empty() && ctx_.loopStack.back() == b;
    }

    void appendSpan(std::vector<StmtPtr>& out) {
        int lo = INT32_MAX, hi = -1;
        for (const auto& s : out) {
            if (s->beginInsn >= 0) lo = std::min(lo, s->beginInsn);
            if (s->endInsn > hi) hi = std::max(hi, s->endInsn);
        }
        if (!out.empty() && hi >= 0) {
            // Compound statement span stored on parent by caller
        }
        (void)lo;
    }

    void setSpan(const StmtPtr& s, const std::vector<StmtPtr>& body) {
        int lo = INT32_MAX, hi = -1;
        for (const auto& c : body) {
            if (c->beginInsn >= 0) lo = std::min(lo, c->beginInsn);
            if (c->endInsn > hi) hi = std::max(hi, c->endInsn);
        }
        if (lo != INT32_MAX) { s->beginInsn = lo; s->endInsn = hi; }
    }

    std::vector<StmtPtr> chain(int b, int follow) {
        ChainKey key = chainKey(b, follow);
        auto cit = chainCache_.find(key);
        if (cit != chainCache_.end()) return cit->second;
        if (!chainInProgress_.insert(key).second) return {};
        std::vector<StmtPtr> out;
        std::set<int> seen;
        while (b >= 0 && b != follow && !ctx_.cfg.isHandler(b) && depth_ < 120 &&
               seen.insert(b).second) {
            tick();
            if (ctx_.loops.count(b)) {
                auto lit = ctx_.loops.find(b);
                int after = -1;
                auto loopStmt = emitLoop(lit->second, follow, after);
                if (loopStmt) out.push_back(loopStmt);
                b = after;
                continue;
            }
            const Block& blk = ctx_.cfg.block(b);
            for (const auto& s : ctx_.blockStmts[b]) out.push_back(s);
            const Insn& term = lastInsn(*ctx_.ir, blk);
            const OpInfo& info = opInfo(term.op);
            int fall = (b + 1 < ctx_.cfg.size() && ctx_.cfg.block(b + 1).begin == blk.end) ? b + 1 : -1;
            if (fall >= 0 && ctx_.cfg.isHandler(fall)) fall = -1;

            if (info.category == OpCategory::Return) {
                auto s = makeStmt(StmtKind::Return);
                if (term.op != Op::ReturnVoid && term.a >= 0) {
                    s->expr = ctx_.resolveReg(term.a, blk.end - 1, ctx_.blockPending[b]);
                    // coerce to declared return type
                    if (!ctx_.method->ret.empty() && ctx_.method->ret != "V" &&
                        s->expr->desc != ctx_.method->ret) {
                        s->expr = coerceReturn(s->expr, ctx_.method->ret, ctx_.hierarchy);
                    }
                }
                s->beginInsn = blk.end - 1;
                s->endInsn = blk.end;
                out.push_back(s);
                b = follow;
            } else if (info.category == OpCategory::Throw) {
                auto s = makeStmt(StmtKind::Throw);
                s->expr = ctx_.resolveReg(term.a, blk.end - 1, ctx_.blockPending[b]);
                s->beginInsn = blk.end - 1;
                s->endInsn = blk.end;
                out.push_back(s);
                b = follow;
            } else if (isGotoOp(term.op)) {
                int t = (term.target >= 0) ? ctx_.cfg.blockOfInsn(term.target) : -1;
                if (t == follow || t < 0) {
                    b = follow;
                } else if (!ctx_.loopStack.empty() && t == ctx_.loopStack.back()) {
                    auto s = makeStmt(StmtKind::Continue);
                    s->beginInsn = blk.end - 1; s->endInsn = blk.end;
                    out.push_back(s);
                    b = follow;
                } else if (std::find(activeLoopExits_.begin(), activeLoopExits_.end(), t) != activeLoopExits_.end()) {
                    auto s = makeStmt(StmtKind::Break);
                    s->beginInsn = blk.end - 1; s->endInsn = blk.end;
                    out.push_back(s);
                    b = follow;
                } else {
                    out.push_back(makeComment("/* jump to block " + std::to_string(t) + " */"));
                    b = t;
                }
            } else if (info.category == OpCategory::Branch) {
                int t = (term.target >= 0) ? ctx_.cfg.blockOfInsn(term.target) : -1;
                int join = ctx_.cfg.ipdom(b);
                if (join == b) join = -1;
                if (join < 0) join = follow;
                handleIf(out, b, blk.end - 1, conditionExpr(ctx_, blk.end - 1, ctx_.blockPending[b]),
                         t, fall, join, follow);
                b = (join >= 0) ? join : follow;
            } else if (info.category == OpCategory::Switch) {
                int join = ctx_.cfg.ipdom(b);
                if (join == b) join = -1;
                if (join < 0) join = follow;
                emitSwitch(out, b, blk.end - 1, join);
                b = (join >= 0) ? join : follow;
            } else {
                b = fall;
            }
        }
        chainInProgress_.erase(key);
        if (chainCache_.size() < kMaxCacheEntries) chainCache_[key] = out;
        return out;
    }

    static ExprPtr coerceReturn(ExprPtr e, const std::string& ret, const ClassHierarchy* hier) {
        if (!e || e->desc.empty()) return e;
        if (e->desc == ret) return e;
        if (e->desc.size() == 1 && ret.size() == 1) return makeCast(e, ret);
        if (hier && (e->desc[0] == 'L' || e->desc[0] == '[') && (ret[0] == 'L' || ret[0] == '[') &&
            hier->isSubtype(e->desc, ret)) return e;
        return e;
    }

    void handleIf(std::vector<StmtPtr>& out, int b, int insnIdx, ExprPtr cond,
                  int t, int f, int join, int follow) {
        (void)follow;
        auto branchChain = [&](int target) {
            if (target < 0 || target == join) return std::vector<StmtPtr>{};
            ++depth_;
            auto r = chain(target, join);
            --depth_;
            return r;
        };
        std::vector<StmtPtr> thenBody, elseBody;
        if (t == join && f >= 0 && f != join) {
            elseBody = branchChain(f);
            cond = makeUnary("!", cond, "Z");
        } else if (f == join && t >= 0 && t != join) {
            thenBody = branchChain(t);
        } else {
            thenBody = branchChain(t);
            elseBody = branchChain(f);
        }
        if (thenBody.empty() && !elseBody.empty()) {
            thenBody = std::move(elseBody);
            elseBody.clear();
            cond = makeUnary("!", cond, "Z");
        }
        if (thenBody.empty() && elseBody.empty()) {
            out.push_back(makeComment("/* empty branch */"));
            return;
        }
        auto s = makeStmt(StmtKind::If);
        s->expr = cond;
        s->body = std::move(thenBody);
        s->elseBody = std::move(elseBody);
        s->beginInsn = insnIdx;
        s->endInsn = insnIdx + 1;
        setSpan(s, s->body);
        if (!s->elseBody.empty()) {
            int lo = s->beginInsn, hi = s->endInsn;
            for (const auto& c : s->elseBody) {
                if (c->beginInsn >= 0) lo = std::min(lo, c->beginInsn);
                if (c->endInsn > hi) hi = std::max(hi, c->endInsn);
            }
            s->beginInsn = lo; s->endInsn = hi;
        }
        out.push_back(s);
    }

    StmtPtr emitLoop(const LoopInfo& info, int follow, int& after) {
        int h = info.header;
        const Block& hb = ctx_.cfg.block(h);
        const Insn& hterm = lastInsn(*ctx_.ir, hb);
        const OpInfo& hinfo = opInfo(hterm.op);
        int fall = (h + 1 < ctx_.cfg.size() && ctx_.cfg.block(h + 1).begin == hb.end) ? h + 1 : -1;
        if (fall >= 0 && ctx_.cfg.isHandler(fall)) fall = -1;

        std::vector<int> savedExits = activeLoopExits_;
        activeLoopExits_.assign(info.exits.begin(), info.exits.end());
        ctx_.loopStack.push_back(h);
        ++depth_;
        StmtPtr result;
        int nextBlock = follow;

        bool hasHeaderCond = (hinfo.category == OpCategory::Branch);
        if (hasHeaderCond) {
            int t = (hterm.target >= 0) ? ctx_.cfg.blockOfInsn(hterm.target) : -1;
            int f = fall;
            ExprPtr cond = conditionExpr(ctx_, hb.end - 1, ctx_.blockPending[h]);
            int bodyEntry = -1, exitBlock = -1;
            bool invert = false;
            if (t >= 0 && info.body.count(t) && f >= 0 && info.exits.count(f)) {
                bodyEntry = t; exitBlock = f;
            } else if (f >= 0 && info.body.count(f) && t >= 0 && info.exits.count(t)) {
                bodyEntry = f; exitBlock = t; invert = true;
            } else if (t >= 0 && info.body.count(t)) {
                bodyEntry = t; exitBlock = info.follow;
            } else if (f >= 0 && info.body.count(f)) {
                bodyEntry = f; exitBlock = info.follow; invert = true;
            }
            if (bodyEntry >= 0) {
                auto s = makeStmt(StmtKind::While);
                s->expr = invert ? makeUnary("!", cond, "Z") : cond;
                s->body = chain(bodyEntry, h);
                s->beginInsn = hb.begin;
                s->endInsn = hb.end;
                setSpan(s, s->body);
                result = s;
                nextBlock = exitBlock >= 0 ? exitBlock : info.follow;
            }
        }
        if (!result) {
            // do-while detection: single latch with conditional backedge
            int latch = (info.latches.size() == 1) ? *info.latches.begin() : -1;
            bool doWhile = false;
            ExprPtr doCond;
            if (latch >= 0 && latch != h) {
                const Block& lb = ctx_.cfg.block(latch);
                const Insn& lt = lastInsn(*ctx_.ir, lb);
                if (opInfo(lt.op).category == OpCategory::Branch) {
                    int t = (lt.target >= 0) ? ctx_.cfg.blockOfInsn(lt.target) : -1;
                    int f = (latch + 1 < ctx_.cfg.size() && ctx_.cfg.block(latch + 1).begin == lb.end) ? latch + 1 : -1;
                    if (t == h && f >= 0 && info.exits.count(f)) {
                        doWhile = true;
                        doCond = conditionExpr(ctx_, lb.end - 1, ctx_.blockPending[latch]);
                    } else if (f == h && t >= 0 && info.exits.count(t)) {
                        doWhile = true;
                        doCond = makeUnary("!", conditionExpr(ctx_, lb.end - 1, ctx_.blockPending[latch]), "Z");
                    }
                }
            }
            if (doWhile) {
                auto s = makeStmt(StmtKind::DoWhile);
                s->expr = doCond;
                s->body = chain(h, latch);
                s->beginInsn = hb.begin;
                s->endInsn = ctx_.cfg.block(latch).end;
                result = s;
                nextBlock = info.follow;
            } else {
                auto s = makeStmt(StmtKind::While);
                s->expr = makeBool(true);
                s->body = chain(h, h);
                s->beginInsn = hb.begin;
                s->endInsn = hb.end;
                setSpan(s, s->body);
                result = s;
                nextBlock = info.follow;
            }
        }
        --depth_;
        ctx_.loopStack.pop_back();
        activeLoopExits_ = std::move(savedExits);
        after = (nextBlock == h) ? follow : nextBlock;
        return result;
    }

    void emitSwitch(std::vector<StmtPtr>& out, int b, int insnIdx, int join) {
        const Block& blk = ctx_.cfg.block(b);
        const Insn& term = lastInsn(*ctx_.ir, blk);
        if (term.dataIndex < 0 || term.dataIndex >= static_cast<int>(ctx_.ir->switches.size())) return;
        const SwitchData& sd = ctx_.ir->switches[term.dataIndex];
        auto s = makeStmt(StmtKind::Switch);
        s->expr = switchExpr(ctx_, insnIdx, ctx_.blockPending[b]);
        s->beginInsn = insnIdx;
        s->endInsn = insnIdx + 1;

        std::map<int, SwitchCase> byTarget;
        for (size_t k = 0; k < sd.labels.size(); ++k) {
            int t = sd.targets[k];
            if (t < 0) continue;
            int tb = ctx_.cfg.blockOfInsn(t);
            if (tb < 0) continue;
            int64_t key = sd.packed ? (sd.firstKey + static_cast<int64_t>(k)) : sd.keys[k];
            byTarget[tb].keys.push_back(key);
        }
        int fall = (b + 1 < ctx_.cfg.size() && ctx_.cfg.block(b + 1).begin == blk.end) ? b + 1 : -1;
        if (fall >= 0 && ctx_.cfg.isHandler(fall)) fall = -1;

        for (const auto& kv : byTarget) {
            SwitchCase sc;
            sc.keys = kv.second.keys;
            if (kv.first != join) {
                ++depth_;
                sc.body = chain(kv.first, join);
                --depth_;
                if (!endsWithJump(sc.body)) {
                    auto br = makeStmt(StmtKind::Break);
                    br->beginInsn = ctx_.cfg.block(kv.first).end - 1;
                    br->endInsn = ctx_.cfg.block(kv.first).end;
                    sc.body.push_back(br);
                }
            } else {
                auto br = makeStmt(StmtKind::Break);
                sc.body.push_back(br);
            }
            s->cases.push_back(std::move(sc));
        }
        if (fall >= 0 && fall != join) {
            SwitchCase def;
            def.isDefault = true;
            ++depth_;
            def.body = chain(fall, join);
            --depth_;
            if (!endsWithJump(def.body)) def.body.push_back(makeStmt(StmtKind::Break));
            s->cases.push_back(std::move(def));
        } else if (s->cases.empty()) {
            SwitchCase def;
            def.isDefault = true;
            def.body.push_back(makeStmt(StmtKind::Break));
            s->cases.push_back(std::move(def));
        }
        setSpan(s, s->cases.empty() ? std::vector<StmtPtr>{} : s->cases.front().body);
        out.push_back(s);
    }

    static bool endsWithJump(const std::vector<StmtPtr>& body) {
        if (body.empty()) return false;
        StmtKind k = body.back()->kind;
        return k == StmtKind::Return || k == StmtKind::Throw || k == StmtKind::Break ||
               k == StmtKind::Continue;
    }

    // --- try/catch insertion -------------------------------------------------

    struct TryGroup {
        int start = 0, end = 0;
        std::vector<const TryEntry*> entries;
    };

    std::set<std::pair<int, int>> applied_;

    std::vector<TryGroup> groups() const {
        std::vector<TryGroup> gs;
        for (const auto& tr : ctx_.ir->tries) {
            if (applied_.count({tr.start, tr.end})) continue;
            auto it = std::find_if(gs.begin(), gs.end(), [&](const TryGroup& g) {
                return g.start == tr.start && g.end == tr.end;
            });
            if (it == gs.end()) {
                TryGroup g;
                g.start = tr.start; g.end = tr.end;
                g.entries.push_back(&tr);
                gs.push_back(std::move(g));
            } else {
                it->entries.push_back(&tr);
            }
        }
        std::sort(gs.begin(), gs.end(), [](const TryGroup& a, const TryGroup& b) {
            if (a.start != b.start) return a.start < b.start;
            return a.end > b.end;
        });
        return gs;
    }

    void insertTries(std::vector<StmtPtr>& list, int minInsn, int maxInsn) {
        tick();
        for (const auto& g : groups()) {
            if (g.start < minInsn || g.end > maxInsn) continue;
            int first = -1, last = -1;
            for (int i = 0; i < static_cast<int>(list.size()); ++i) {
                const StmtPtr& s = list[i];
                if (s->kind == StmtKind::Try || s->kind == StmtKind::Comment) continue;
                if (s->beginInsn >= g.start && s->endInsn <= g.end) {
                    if (first < 0) first = i;
                    last = i;
                } else if (first >= 0) {
                    break;
                }
            }
            if (first < 0 || last < first) continue;
            auto tryStmt = makeStmt(StmtKind::Try);
            tryStmt->body.assign(list.begin() + first, list.begin() + last + 1);
            tryStmt->beginInsn = g.start;
            tryStmt->endInsn = g.end;
            bool ok = true;
            for (const TryEntry* tr : g.entries) {
                CatchClause cc;
                cc.type = tr->type.empty() ? "Ljava/lang/Throwable;" : tr->type;
                auto it = ctx_.catchVarName.find(tr->handler);
                cc.var = (it != ctx_.catchVarName.end()) ? it->second : "e";
                int hb = ctx_.cfg.blockOfInsn(tr->handler);
                int catchFollow = ctx_.cfg.blockOfInsn(g.end);
                if (hb >= 0) {
                    ++depth_;
                    cc.body = chain(hb, catchFollow);
                    --depth_;
                }
                tryStmt->catches.push_back(std::move(cc));
            }
            // Order catch clauses from most specific to least specific
            if (ctx_.hierarchy) {
                std::stable_sort(tryStmt->catches.begin(), tryStmt->catches.end(),
                                 [&](const CatchClause& a, const CatchClause& b) {
                                     return ctx_.hierarchy->isSubtype(a.type, b.type);
                                 });
            }
            if (!ok) continue;
            applied_.insert({g.start, g.end});
            std::vector<StmtPtr> replacement;
            replacement.push_back(tryStmt);
            list.erase(list.begin() + first, list.begin() + last + 1);
            list.insert(list.begin() + first, replacement.begin(), replacement.end());
        }
        // Recurse into compound statements for nested try ranges.
        // Cached chains may share statement subtrees, so visit each node once.
        for (auto& s : list) {
            if (!triedStmts_.insert(s.get()).second) continue;
            if (s->kind == StmtKind::If) {
                insertTries(s->body, s->beginInsn, s->endInsn);
                insertTries(s->elseBody, s->beginInsn, s->endInsn);
            } else if (s->kind == StmtKind::While || s->kind == StmtKind::DoWhile ||
                       s->kind == StmtKind::Synchronized) {
                insertTries(s->body, s->beginInsn, s->endInsn);
            } else if (s->kind == StmtKind::Try) {
                insertTries(s->body, s->beginInsn, s->endInsn);
            } else if (s->kind == StmtKind::Switch) {
                for (auto& c : s->cases) insertTries(c.body, s->beginInsn, s->endInsn);
            }
        }
    }
};

void structureMethod(MethodContext& ctx) {
    Structurer st(ctx);
    ctx.method->body = st.run();
}

}  // namespace s2j
