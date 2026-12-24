#include "analysis.hpp"

#include <algorithm>
#include <functional>
#include <map>
#include <queue>
#include <set>

#include "s2j/opcodes.hpp"

namespace s2j {

namespace {

bool isMoveResult(Op op) {
    return op == Op::MoveResult || op == Op::MoveResultWide || op == Op::MoveResultObject;
}

bool isInvoke(Op op) {
    const OpInfo& i = opInfo(op);
    return i.category == OpCategory::Invoke;
}

bool isGoto(Op op) {
    return op == Op::Goto || op == Op::Goto16 || op == Op::Goto32;
}

bool isBranchLabel(const MethodIR& ir, int idx) {
    for (const auto& kv : ir.labels) {
        if (kv.second == idx) return true;
    }
    return false;
}

TypeVal defTypeOf(const MethodContext& ctx, int defId) {
    if (defId < 0) {
        int r = -1 - defId;
        if (r == ctx.ir->thisReg && ctx.cls) return typeFromDescriptor(ctx.cls->desc);
        int startWord = (ctx.ir->thisReg >= 0) ? 1 : 0;
        int off = (r - ctx.ir->paramStart) - startWord;
        int word = 0;
        for (size_t pi = 0; pi < ctx.method->params.size(); ++pi) {
            int width = typeWordCount(ctx.method->params[pi]);
            if (word == off) return typeFromDescriptor(ctx.method->params[pi]);
            word += width;
        }
        return {};
    }
    if (defId < 0 || defId >= static_cast<int>(ctx.ir->insns.size())) return {};
    const Insn& ins = ctx.ir->insns[defId];
    const OpInfo& info = opInfo(ins.op);
    switch (info.category) {
        case OpCategory::Const:
            if (ins.op == Op::ConstString || ins.op == Op::ConstStringJumbo)
                return typeFromDescriptor("Ljava/lang/String;");
            if (ins.op == Op::ConstClass) return typeFromDescriptor("Ljava/lang/Class;");
            return {};
        case OpCategory::New:
            return typeFromDescriptor(ins.type);
        case OpCategory::FieldGet:
            return typeFromDescriptor(ins.field.type);
        case OpCategory::ArrayGet:
            return typeFromDescriptor(opResultType(ins.op));
        case OpCategory::Invoke:
            return typeFromDescriptor(ins.method.ret);
        case OpCategory::Unary:
        case OpCategory::Binary:
            return typeFromDescriptor(opResultType(ins.op));
        case OpCategory::Compare:
            return {TyKind::Int, ""};
        case OpCategory::InstanceOf:
            return {TyKind::Boolean, ""};
        case OpCategory::MoveResult:
            if (ins.op == Op::MoveException) {
                for (const auto& tr : ctx.ir->tries) {
                    if (tr.handler == defId && !tr.type.empty())
                        return typeFromDescriptor(tr.type);
                }
            }
            return {};
        default:
            return {};
    }
}

bool typesCompatible(const TypeVal& a, const TypeVal& b) {
    if (!a.valid() || !b.valid()) return true;
    if (a.isIntegral() && b.isIntegral()) return true;
    if (a.isReference() && b.isReference()) return true;
    return a.kind == b.kind;
}

}  // namespace

void normalizeIR(MethodIR& ir) {
    int n = static_cast<int>(ir.insns.size());
    for (int i = 0; i + 1 < n; ++i) {
        Insn& cur = ir.insns[i];
        Insn& next = ir.insns[i + 1];
        if (isInvoke(cur.op) && isMoveResult(next.op) && next.dst >= 0) {
            cur.dst = next.dst;
            next.op = Op::Nop;
        } else if ((cur.op == Op::FilledNewArray || cur.op == Op::FilledNewArrayRange) &&
                   next.op == Op::MoveResultObject && next.dst >= 0) {
            cur.dst = next.dst;
            next.op = Op::Nop;
        } else if (cur.op == Op::NewArray && next.op == Op::FillArrayData && next.a == cur.dst &&
                   next.dataIndex >= 0 && next.dataIndex < static_cast<int>(ir.arrays.size())) {
            cur.dataIndex = next.dataIndex;
            next.op = Op::Nop;
        } else if (cur.op == Op::NewInstance && isInvoke(next.op) &&
                   next.method.valid && next.method.name == "<init>" &&
                   !next.regs.empty() && next.regs[0] == cur.dst &&
                   !isBranchLabel(ir, i + 1)) {
            cur.hasInit = true;
            cur.initMethod = next.method;
            cur.initArgs.assign(next.regs.begin() + 1, next.regs.end());
            next.op = Op::Nop;
        }
    }
}

int insnDefReg(const Insn& ins) {
    const OpInfo& info = opInfo(ins.op);
    if (ins.op == Op::CheckCast) return -1;  // type refinement, not a new value
    if (ins.op == Op::MoveException || isMoveResult(ins.op) ||
        ins.op == Op::FilledNewArray || ins.op == Op::FilledNewArrayRange ||
        info.category == OpCategory::Invoke) {
        return ins.dst;
    }
    if (info.hasDst) return ins.dst;
    return -1;
}

std::vector<int> insnSrcRegs(const Insn& ins) {
    const OpInfo& info = opInfo(ins.op);
    std::vector<int> r;
    if (ins.op == Op::NewInstance) {
        for (int x : ins.initArgs) if (x >= 0) r.push_back(x);
        return r;
    }
    if (info.category == OpCategory::Invoke || ins.op == Op::FilledNewArray ||
        ins.op == Op::FilledNewArrayRange) {
        for (int x : ins.regs) if (x >= 0) r.push_back(x);
        return r;
    }
    if (ins.op == Op::NewArray || ins.op == Op::ArrayLength || ins.op == Op::Throw ||
        ins.op == Op::MonitorEnter || ins.op == Op::MonitorExit || ins.op == Op::CheckCast ||
        ins.op == Op::InstanceOf || ins.op == Op::FillArrayData) {
        if (ins.a >= 0) r.push_back(ins.a);
        return r;
    }
    for (int i = 0; i < info.srcRegs; ++i) {
        int x = (i == 0) ? ins.a : (i == 1) ? ins.b : -1;
        if (x >= 0) r.push_back(x);
    }
    return r;
}

bool insnHasEffect(const Insn& ins) {
    const OpInfo& info = opInfo(ins.op);
    switch (info.category) {
        case OpCategory::Invoke:
        case OpCategory::FieldPut:
        case OpCategory::ArrayPut:
        case OpCategory::New:
        case OpCategory::Monitor:
        case OpCategory::Throw:
        case OpCategory::Return:
            return true;
        default:
            return false;
    }
}

static bool exprHasEffect(const ExprPtr& e) {
    if (!e) return false;
    switch (e->kind) {
        case ExprKind::Call:
        case ExprKind::NewArray:
        case ExprKind::Field:
        case ExprKind::Array:
        case ExprKind::ArrayLength:
        case ExprKind::Raw:
            return true;
        case ExprKind::Cast:
        case ExprKind::InstanceOf:
        case ExprKind::Unary:
            return exprHasEffect(e->obj);
        case ExprKind::Binary:
            return exprHasEffect(e->lhs) || exprHasEffect(e->rhs);
        case ExprKind::Cond:
            return exprHasEffect(e->cond) || exprHasEffect(e->lhs) || exprHasEffect(e->rhs);
        default:
            return false;
    }
}

std::string MethodContext::varOf(int reg, int insnIdx) const {
    if (reg < 0) return "";
    if (reg == ir->thisReg && !method->flags.empty()) {
        // Prefer named 'this' web when available
        for (const auto& w : webs) if (w.isThis) return w.name;
    }
    if (insnIdx >= 0 && insnIdx < static_cast<int>(regWebAt.size())) {
        auto it = regWebAt[insnIdx].find(reg);
        if (it != regWebAt[insnIdx].end() && it->second >= 0 &&
            it->second < static_cast<int>(webs.size())) {
            return webs[it->second].name;
        }
    }
    return "v" + std::to_string(reg);
}

ExprPtr MethodContext::resolveReg(int reg, int useIdx, std::map<int, PendingVal>& pending) const {
    auto it = pending.find(reg);
    if (it != pending.end()) return it->second.expr;
    std::string name = varOf(reg, useIdx);
    if (name == "this") {
        auto e = std::make_shared<Expr>();
        e->kind = ExprKind::This;
        e->desc = cls ? cls->desc : "Ljava/lang/Object;";
        return e;
    }
    auto e = makeVar(name);
    if (useIdx >= 0 && useIdx < static_cast<int>(regWebAt.size())) {
        auto wit = regWebAt[useIdx].find(reg);
        if (wit != regWebAt[useIdx].end() && wit->second >= 0 &&
            wit->second < static_cast<int>(webs.size())) {
            e->desc = webs[wit->second].desc;
        }
    }
    return e;
}

void buildWebs(MethodContext& ctx) {
    MethodIR& ir = *ctx.ir;
    int n = static_cast<int>(ir.insns.size());
    ctx.defReg.assign(n, -1);
    std::vector<int> defs;
    for (int i = 0; i < n; ++i) {
        int d = insnDefReg(ir.insns[i]);
        ctx.defReg[i] = d;
        if (d >= 0) defs.push_back(i);
    }
    // Pseudo defs for parameters / this
    std::set<int> paramRegs;
    if (ctx.ir->thisReg >= 0) paramRegs.insert(ctx.ir->thisReg);
    for (int r : ctx.ir->paramRegs) paramRegs.insert(r);
    std::map<int, int> pseudoDef;
    for (int r : paramRegs) {
        int id = -1 - r;
        pseudoDef[r] = id;
        ctx.paramPseudoDef[r] = id;
        defs.push_back(id);
    }

    int totalDefs = static_cast<int>(defs.size());
    std::map<int, int> defSlot;
    for (int i = 0; i < totalDefs; ++i) defSlot[defs[i]] = i;

    // Predecessors including exception edges (for reaching definitions)
    CFG& cfg = ctx.cfg;
    std::vector<std::vector<int>> preds(cfg.size());
    for (int b = 0; b < cfg.size(); ++b) {
        for (int p : cfg.block(b).pred) preds[b].push_back(p);
    }
    auto handlerBlockOf = [&](int handlerInsn) {
        for (int b = 0; b < cfg.size(); ++b) {
            if (cfg.block(b).begin <= handlerInsn && handlerInsn < cfg.block(b).end) return b;
        }
        return -1;
    };
    for (const auto& tr : ir.tries) {
        int hb = handlerBlockOf(tr.handler);
        if (hb < 0) continue;
        for (int b = 0; b < cfg.size(); ++b) {
            const Block& blk = cfg.block(b);
            if (blk.begin < tr.end && blk.end > tr.start) {
                if (std::find(preds[hb].begin(), preds[hb].end(), b) == preds[hb].end())
                    preds[hb].push_back(b);
            }
        }
    }

    // Reaching definitions: bitset per block over def slots
    const int words = (totalDefs + 63) / 64;
    std::vector<std::vector<uint64_t>> in(cfg.size(), std::vector<uint64_t>(words, 0));
    std::vector<std::vector<uint64_t>> out(cfg.size(), std::vector<uint64_t>(words, 0));
    std::vector<std::vector<uint64_t>> gen(cfg.size(), std::vector<uint64_t>(words, 0));
    std::vector<std::vector<uint64_t>> kill(cfg.size(), std::vector<uint64_t>(words, 0));

    // Entry pseudo defs
    int entry = cfg.entry();
    for (int r : paramRegs) {
        int slot = defSlot[-1 - r];
        gen[entry][slot / 64] |= (1ULL << (slot % 64));
    }
    std::map<int, std::vector<int>> slotsByReg;
    for (int s = 0; s < totalDefs; ++s) {
        int d = defs[s];
        int r = (d >= 0) ? ctx.defReg[d] : (-1 - d);
        slotsByReg[r].push_back(s);
    }
    for (int b = 0; b < cfg.size(); ++b) {
        const Block& blk = cfg.block(b);
        for (int i = blk.begin; i < blk.end; ++i) {
            int d = ctx.defReg[i];
            if (d < 0) continue;
            int slot = defSlot[i];
            gen[b][slot / 64] |= (1ULL << (slot % 64));
            for (int os : slotsByReg[d]) kill[b][os / 64] |= (1ULL << (os % 64));
        }
    }

    auto bitsetUnion = [&](std::vector<uint64_t>& dst, const std::vector<uint64_t>& src) {
        bool changed = false;
        for (int w = 0; w < words; ++w) {
            uint64_t nv = dst[w] | src[w];
            if (nv != dst[w]) { dst[w] = nv; changed = true; }
        }
        return changed;
    };
    bool changed = true;
    for (int iter = 0; iter < 100 && changed; ++iter) {
        changed = false;
        for (int b = 0; b < cfg.size(); ++b) {
            std::vector<uint64_t> nin(words, 0);
            for (int p : preds[b]) bitsetUnion(nin, out[p]);
            if (nin != in[b]) { in[b] = std::move(nin); changed = true; }
            std::vector<uint64_t> nout = in[b];
            for (int w = 0; w < words; ++w) nout[w] = gen[b][w] | (nout[w] & ~kill[b][w]);
            if (nout != out[b]) { out[b] = std::move(nout); changed = true; }
        }
    }

    // Union-find over def slots
    std::vector<int> parent(totalDefs);
    std::function<int(int)> find = [&](int x) {
        while (parent[x] != x) { parent[x] = parent[parent[x]]; x = parent[x]; }
        return x;
    };
    auto unite = [&](int a, int b) {
        a = find(a); b = find(b);
        if (a != b) parent[b] = a;
    };
    for (int i = 0; i < totalDefs; ++i) parent[i] = i;

    // Reaching defs at each instruction
    ctx.regWebAt.assign(n, {});
    for (int b = 0; b < cfg.size(); ++b) {
        const Block& blk = cfg.block(b);
        std::vector<uint64_t> cur = in[b];
        if (b == entry) {
            for (int r : paramRegs) {
                int slot = defSlot[-1 - r];
                cur[slot / 64] |= (1ULL << (slot % 64));
            }
        }
        for (int i = blk.begin; i < blk.end; ++i) {
            std::vector<int> srcs = insnSrcRegs(ir.insns[i]);
            std::set<int> usedRegs(srcs.begin(), srcs.end());
            std::map<int, int> bestByReg;
            for (int s = 0; s < totalDefs; ++s) {
                if (!(cur[s / 64] & (1ULL << (s % 64)))) continue;
                int d = defs[s];
                int r = (d >= 0) ? ctx.defReg[d] : (-1 - d);
                auto it = bestByReg.find(r);
                if (it == bestByReg.end()) bestByReg[r] = s;
                else {
                    if (usedRegs.count(r)) unite(it->second, s);
                    bestByReg[r] = s;  // most recent definition in layout order
                }
            }
            for (const auto& kv : bestByReg) ctx.regWebAt[i][kv.first] = kv.second;
            int d = ctx.defReg[i];
            if (d >= 0) {
                int slot = defSlot[i];
                for (int w = 0; w < words; ++w) cur[w] &= ~kill[b][w];
                cur[slot / 64] |= (1ULL << (slot % 64));
            }
        }
    }

    // Group definitions inside each root by compatible Java types.
    std::map<int, std::vector<int>> rootDefs;
    for (int s = 0; s < totalDefs; ++s) rootDefs[find(s)].push_back(defs[s]);
    for (auto& kv : rootDefs) {
        std::sort(kv.second.begin(), kv.second.end(), [](int a, int b) {
            if ((a < 0) != (b < 0)) return a < b;
            return a < b;
        });
    }

    // Build final Web objects (one per type-compatible subgroup).
    std::map<int, int> defToWebId;  // def id -> web id
    std::map<std::string, int> used;
    std::map<int, int> rootPrimaryWeb;
    for (const auto& rk : rootDefs) {
        int root = rk.first;
        const std::vector<int>& rdefs = rk.second;
        int reg = (rdefs.front() >= 0) ? ctx.defReg[rdefs.front()] : (-1 - rdefs.front());
        std::vector<std::vector<int>> groups;
        std::vector<TypeVal> groupTypes;
        for (int d : rdefs) {
            TypeVal t = defTypeOf(ctx, d);
            int chosen = -1;
            for (size_t g = 0; g < groups.size(); ++g) {
                if (typesCompatible(groupTypes[g], t)) { chosen = static_cast<int>(g); break; }
            }
            if (chosen < 0) {
                groups.push_back({});
                groupTypes.push_back(TypeVal{});
                chosen = static_cast<int>(groups.size()) - 1;
            }
            groups[chosen].push_back(d);
            groupTypes[chosen] = mergeType(groupTypes[chosen], t, ctx.hierarchy);
        }
        for (size_t g = 0; g < groups.size(); ++g) {
            Web w;
            w.id = static_cast<int>(ctx.webs.size());
            w.reg = reg;
            w.type = groupTypes[g].valid() ? groupTypes[g] : TypeVal{TyKind::Int, ""};
            w.desc = w.type.descriptor();
            w.defs = groups[g];
            for (int d : groups[g]) defToWebId[d] = w.id;
            if (g == 0) rootPrimaryWeb[root] = w.id;
            // Parameter / this / catch flags
            for (int d : groups[g]) {
                if (d < 0) {
                    int pr = -1 - d;
                    w.reg = pr;
                    if (pr == ctx.ir->thisReg) {
                        w.isThis = true;
                        w.name = "this";
                    } else {
                        w.isParam = true;
                        int startWord = (ctx.ir->thisReg >= 0) ? 1 : 0;
                        int off = (pr - ctx.ir->paramStart) - startWord;
                        int word = 0, pi = 0;
                        for (; pi < static_cast<int>(ctx.method->params.size()); ++pi) {
                            int width = typeWordCount(ctx.method->params[pi]);
                            if (word == off) break;
                            word += width;
                        }
                        w.paramIndex = pi;
                        w.name = "p" + std::to_string(std::max(0, pi));
                    }
                } else if (ctx.ir->insns[d].op == Op::MoveException) {
                    for (const auto& tr : ir.tries) {
                        if (tr.handler == d) { w.isCatch = true; break; }
                    }
                }
            }
            if (w.name.empty()) {
                std::string base = "v" + std::to_string(std::max(0, w.reg));
                std::string name = base;
                int suffix = 1;
                while (used.count(name)) name = base + "_" + std::to_string(suffix++);
                w.name = name;
            }
            used[w.name]++;
            ctx.webs.push_back(std::move(w));
        }
    }

    ctx.defToWeb.assign(n, -1);
    for (int i = 0; i < n; ++i) {
        if (ctx.defReg[i] < 0) continue;
        auto it = defToWebId.find(i);
        ctx.defToWeb[i] = (it == defToWebId.end()) ? -1 : it->second;
    }
    // Catch handler exception variables
    for (const auto& tr : ir.tries) {
        if (tr.handler < 0 || tr.handler >= n) continue;
        const Insn& h = ir.insns[tr.handler];
        if (h.op != Op::MoveException || h.dst < 0) continue;
        int w = ctx.defToWeb[tr.handler];
        if (w < 0) continue;
        if (!ctx.webs[w].isCatch) {
            ctx.webs[w].isCatch = true;
            int idx = 0;
            for (const auto& other : ctx.webs) if (other.isCatch) ++idx;
            ctx.webs[w].name = (idx <= 1) ? "e" : ("e" + std::to_string(idx));
        }
        ctx.catchVarName[tr.handler] = ctx.webs[w].name;
    }
    // Map reaching def slots to the type-specific web ids at each instruction
    for (int i = 0; i < n; ++i) {
        for (auto& kv : ctx.regWebAt[i]) {
            if (kv.second < 0 || kv.second >= totalDefs) { kv.second = -1; continue; }
            auto it = defToWebId.find(defs[kv.second]);
            kv.second = (it == defToWebId.end()) ? -1 : it->second;
        }
    }
}

void inferTypes(MethodContext& ctx) {
    MethodIR& ir = *ctx.ir;
    int n = static_cast<int>(ir.insns.size());
    for (auto& w : ctx.webs) {
        w.type.kind = TyKind::Unknown;
        w.desc = "I";
    }
    // Parameter types
    const auto& params = ctx.method->params;
    int word = 0;
    for (size_t pi = 0; pi < params.size(); ++pi) {
        int width = typeWordCount(params[pi]);
        if (word < static_cast<int>(ir.paramRegs.size())) {
            int r = ir.paramRegs[word];
            auto it = ctx.paramPseudoDef.find(r);
            if (it != ctx.paramPseudoDef.end()) {
                for (size_t wi = 0; wi < ctx.webs.size(); ++wi) {
                    for (int d : ctx.webs[wi].defs) {
                        if (d == it->second) {
                            ctx.webs[wi].type = typeFromDescriptor(params[pi]);
                            ctx.webs[wi].desc = params[pi];
                        }
                    }
                }
            }
        }
        word += width;
    }
    if (ir.thisReg >= 0 && ctx.cls) {
        for (auto& w : ctx.webs) {
            if (w.isThis) {
                w.type = typeFromDescriptor(ctx.cls->desc);
                w.desc = ctx.cls->desc;
            }
        }
    }
    // Catch types
    for (const auto& tr : ir.tries) {
        if (tr.handler < 0 || tr.handler >= n) continue;
        int w = ctx.defToWeb[tr.handler];
        if (w < 0 || tr.type.empty()) continue;
        TypeVal t = typeFromDescriptor(tr.type);
        ctx.webs[w].type = mergeType(ctx.webs[w].type, t, ctx.hierarchy);
        ctx.webs[w].desc = ctx.webs[w].type.descriptor();
    }

    // Iterative constraint propagation
    for (int iter = 0; iter < 12; ++iter) {
        bool changed = false;
        auto apply = [&](int reg, int at, const TypeVal& t) {
            if (reg < 0 || !t.valid() || at < 0 || at >= static_cast<int>(ctx.regWebAt.size())) return;
            auto it = ctx.regWebAt[at].find(reg);
            if (it == ctx.regWebAt[at].end() || it->second < 0) return;
            Web& w = ctx.webs[it->second];
            TypeVal merged = mergeType(w.type, t, ctx.hierarchy);
            if (merged.kind != w.type.kind || merged.desc != w.type.desc) {
                w.type = merged;
                changed = true;
            }
        };
        for (int i = 0; i < n; ++i) {
            const Insn& ins = ir.insns[i];
            const OpInfo& info = opInfo(ins.op);
            int dw = (ins.dst >= 0 && i < static_cast<int>(ctx.defToWeb.size()))
                         ? ctx.defToWeb[i] : -1;
            auto defType = [&](const char* d) {
                if (dw < 0 || !d || !*d) return;
                TypeVal t = typeFromDescriptor(d);
                Web& w = ctx.webs[dw];
                TypeVal m = mergeType(w.type, t, ctx.hierarchy);
                if (m.kind != w.type.kind || m.desc != w.type.desc) { w.type = m; changed = true; }
            };
            switch (info.category) {
                case OpCategory::Const:
                    if (ins.op == Op::ConstString || ins.op == Op::ConstStringJumbo)
                        defType("Ljava/lang/String;");
                    else if (ins.op == Op::ConstClass)
                        defType("Ljava/lang/Class;");
                    break;
                case OpCategory::New:
                    if (ins.op == Op::NewInstance) defType(ins.type.c_str());
                    else if (!ins.type.empty()) defType(ins.type.c_str());
                    break;
                case OpCategory::FieldGet:
                    defType(ins.field.type.c_str());
                    if (ins.field.valid) apply(ins.a, i, typeFromDescriptor(ins.field.owner));
                    break;
                case OpCategory::FieldPut: {
                    if (ins.field.valid) {
                        bool isStatic = std::string(info.name).rfind("sput", 0) == 0;
                        if (!isStatic) apply(ins.b, i, typeFromDescriptor(ins.field.owner));
                        apply(ins.a, i, typeFromDescriptor(ins.field.type));
                    }
                    break;
                }
                case OpCategory::ArrayGet: {
                    const char* rt = opResultType(ins.op);
                    defType(rt);
                    apply(ins.b, i, typeFromDescriptor("I"));
                    break;
                }
                case OpCategory::ArrayPut: {
                    const char* at = opAccessType(ins.op);
                    if (ins.regs.size() > 2) apply(ins.regs[2], i, typeFromDescriptor("I"));
                    apply(ins.b, i, typeFromDescriptor(at));
                    break;
                }
                case OpCategory::Invoke: {
                    if (ins.method.valid) {
                        defType(ins.method.ret.c_str());
                        size_t off = (ins.method.name == "<init>" || info.category == OpCategory::Invoke)
                                         ? 0 : 0;
                        (void)off;
                        bool isStatic = (ins.op == Op::InvokeStatic || ins.op == Op::InvokeStaticRange);
                        size_t argOff = isStatic ? 0 : 1;
                        if (!isStatic && !ins.regs.empty())
                            apply(ins.regs[0], i, typeFromDescriptor(ins.method.owner));
                        for (size_t k = 0; k < ins.method.params.size() && k + argOff < ins.regs.size(); ++k)
                            apply(ins.regs[k + argOff], i, typeFromDescriptor(ins.method.params[k]));
                    }
                    break;
                }
                case OpCategory::Unary:
                case OpCategory::Binary:
                case OpCategory::Compare: {
                    const char* rt = opResultType(ins.op);
                    defType(rt);
                    const char* at = opAccessType(ins.op);
                    if (at && *at) {
                        apply(ins.a, i, typeFromDescriptor(at));
                        if (ins.b >= 0) apply(ins.b, i, typeFromDescriptor(at));
                    }
                    break;
                }
                case OpCategory::InstanceOf:
                    defType("Z");
                    apply(ins.a, i, typeFromDescriptor("Ljava/lang/Object;"));
                    break;
                case OpCategory::CheckCast: {
                    ctx.castHint[i] = ins.type;
                    apply(ins.a, i, typeFromDescriptor(ins.type));
                    break;
                }
                case OpCategory::Move:
                case OpCategory::MoveResult:
                    if (ins.a >= 0) {
                        auto it = ctx.regWebAt[i].find(ins.a);
                        if (it != ctx.regWebAt[i].end() && it->second >= 0) {
                            TypeVal t = ctx.webs[it->second].type;
                            if (t.valid() && dw >= 0) {
                                TypeVal m = mergeType(ctx.webs[dw].type, t, ctx.hierarchy);
                                if (m.kind != ctx.webs[dw].type.kind || m.desc != ctx.webs[dw].type.desc) {
                                    ctx.webs[dw].type = m; changed = true;
                                }
                            }
                        }
                    }
                    break;
                case OpCategory::Return:
                    apply(ins.a, i, typeFromDescriptor(ctx.method->ret));
                    break;
                case OpCategory::Throw:
                    apply(ins.a, i, typeFromDescriptor("Ljava/lang/Throwable;"));
                    break;
                case OpCategory::Monitor:
                    apply(ins.a, i, typeFromDescriptor("Ljava/lang/Object;"));
                    break;
                default:
                    break;
            }
        }
        if (!changed) break;
    }

    for (auto& w : ctx.webs) {
        if (!w.type.valid()) {
            w.type = {TyKind::Int, ""};
        }
        w.desc = w.type.descriptor();
    }
}

void detectLoops(MethodContext& ctx) {
    CFG& cfg = ctx.cfg;
    int n = cfg.size();
    std::vector<std::set<int>> backedgeSources(n);
    for (int b = 0; b < n; ++b) {
        if (!cfg.block(b).isReachable) continue;
        for (int s : cfg.block(b).succ) {
            if (cfg.dominates(s, b)) backedgeSources[s].insert(b);
        }
    }
    for (int h = 0; h < n; ++h) {
        if (backedgeSources[h].empty()) continue;
        LoopInfo info;
        info.header = h;
        info.latches = backedgeSources[h];
        info.body.insert(h);
        std::queue<int> q;
        for (int l : info.latches) q.push(l);
        while (!q.empty()) {
            int cur = q.front(); q.pop();
            if (!info.body.insert(cur).second) continue;
            for (int p : cfg.block(cur).pred) q.push(p);
        }
        for (int b : info.body) {
            for (int s : cfg.block(b).succ) {
                if (!info.body.count(s)) info.exits.insert(s);
            }
        }
        int follow = -1;
        for (int e : info.exits) {
            if (follow == -1 || cfg.block(e).rpo < cfg.block(follow).rpo) follow = e;
        }
        info.follow = follow;
        ctx.loops[h] = std::move(info);
    }
}

}  // namespace s2j
