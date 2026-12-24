#include "analysis.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>

#include "s2j/opcodes.hpp"

namespace s2j {

namespace {

float bitsToFloat(int64_t bits) {
    uint32_t u = static_cast<uint32_t>(bits);
    float f;
    std::memcpy(&f, &u, sizeof(f));
    return f;
}

double bitsToDouble(int64_t bits) {
    uint64_t u = static_cast<uint64_t>(bits);
    double d;
    std::memcpy(&d, &u, sizeof(d));
    return d;
}

bool isStaticOp(Op op) {
    const char* n = opInfo(op).name;
    return std::strncmp(n, "sget", 4) == 0 || std::strncmp(n, "sput", 4) == 0 ||
           op == Op::InvokeStatic || op == Op::InvokeStaticRange;
}

bool isWidening(const std::string& from, const std::string& to) {
    if (from == to) return true;
    static const std::vector<std::vector<std::string>> chains = {
        {"B", "S", "I", "J", "F", "D"},
        {"C", "I", "J", "F", "D"},
        {"Z", "I", "J", "F", "D"},
        {"I", "J", "F", "D"},
        {"J", "F", "D"},
        {"F", "D"}
    };
    for (const auto& chain : chains) {
        auto it = std::find(chain.begin(), chain.end(), from);
        if (it == chain.end()) continue;
        for (auto jt = it; jt != chain.end(); ++jt) if (*jt == to) return true;
    }
    return false;
}

ExprPtr coerce(ExprPtr e, const std::string& target, const ClassHierarchy* hier) {
    if (!e || target.empty()) return e;
    // Reinterpret raw integer bit constants when target is floating point
    if (e->kind == ExprKind::Const && e->constKind == ConstKind::Int) {
        if (target == "F") return makeFloat(bitsToFloat(e->ival));
        if (target == "D") return makeDouble(bitsToDouble(e->ival));
        if (target == "J") return makeLong(e->ival);
        if (target == "Z") return makeBool(e->ival != 0);
    }
    if (e->kind == ExprKind::Const && e->constKind == ConstKind::Long) {
        if (target == "D") return makeDouble(bitsToDouble(e->ival));
    }
    if (e->kind == ExprKind::Const && e->constKind == ConstKind::Null) {
        e->desc = target;
        return e;
    }
    const std::string from = e->desc;
    if (from.empty() || from == target) return e;
    if (target == "Z" && (from == "I" || from == "B" || from == "S" || from == "C")) {
        return makeBinary("!=", e, makeInt(0), "Z");
    }
    if (isWidening(from, target)) return e;
    if (from.size() == 1 && target.size() == 1) return makeCast(e, target);
    if (from[0] == 'L' || from[0] == '[') {
        if (target[0] == 'L' || target[0] == '[') {
            if (hier && hier->isSubtype(from, target)) return e;
            return makeCast(e, target);
        }
    }
    return e;
}

ExprPtr literalForConst(const Insn& ins, const std::string& target) {
    if (ins.op == Op::ConstWide16 || ins.op == Op::ConstWide32 || ins.op == Op::ConstWide ||
        ins.op == Op::ConstWideHigh16) {
        if (target == "D") return makeDouble(bitsToDouble(ins.lit));
        return makeLong(ins.lit);
    }
    if (target == "F") return makeFloat(bitsToFloat(ins.lit));
    if (target == "Z") return makeBool(ins.lit != 0);
    if (target == "J") return makeLong(ins.lit);
    if (target == "D") return makeDouble(bitsToDouble(ins.lit));
    if (target.size() > 1 && (target[0] == 'L' || target[0] == '[') && ins.lit == 0)
        return makeNull(target);
    return makeInt(ins.lit);
}

ExprPtr arrayElementLiteral(int64_t bits, const std::string& elemDesc) {
    if (elemDesc == "F") return makeFloat(bitsToFloat(bits));
    if (elemDesc == "D") return makeDouble(bitsToDouble(bits));
    if (elemDesc == "J") return makeLong(bits);
    if (elemDesc == "Z") return makeBool(bits != 0);
    if (elemDesc == "B") return makeCast(makeInt(static_cast<int8_t>(bits)), "B");
    if (elemDesc == "C") return makeCast(makeInt(static_cast<uint16_t>(bits)), "C");
    if (elemDesc == "S") return makeCast(makeInt(static_cast<int16_t>(bits)), "S");
    return makeInt(bits);
}

std::string targetTypeOfWeb(const MethodContext& ctx, int insnIdx) {
    int d = ctx.defReg[insnIdx];
    if (d < 0 || insnIdx >= static_cast<int>(ctx.defToWeb.size())) return "";
    int w = ctx.defToWeb[insnIdx];
    if (w < 0 || w >= static_cast<int>(ctx.webs.size())) return "";
    return ctx.webs[w].desc;
}

bool exprHasEffect(const ExprPtr& e) {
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

}  // namespace

static ExprPtr exprForDef(MethodContext& ctx, int i, std::map<int, PendingVal>& pending) {
    MethodIR& ir = *ctx.ir;
    const Insn& ins = ir.insns[i];
    const OpInfo& info = opInfo(ins.op);
    const std::string wdesc = targetTypeOfWeb(ctx, i);
    auto res = [&](int r) { return ctx.resolveReg(r, i, pending); };
    auto resCoerced = [&](int r, const std::string& t) { return coerce(res(r), t, ctx.hierarchy); };

    switch (info.category) {
        case OpCategory::Move:
        case OpCategory::MoveResult:
            return res(ins.a);
        case OpCategory::Const:
            if (ins.op == Op::ConstString || ins.op == Op::ConstStringJumbo)
                return makeString(ins.str);
            if (ins.op == Op::ConstClass) {
                auto e = std::make_shared<Expr>();
                e->kind = ExprKind::Const;
                e->constKind = ConstKind::Class;
                e->desc = ins.type;
                return e;
            }
            if (ins.op == Op::ConstMethodHandle || ins.op == Op::ConstMethodType)
                return makeRaw("/* method handle/type */ null", "Ljava/lang/Object;");
            return literalForConst(ins, wdesc);
        case OpCategory::New: {
            if (ins.op == Op::NewInstance) {
                auto e = std::make_shared<Expr>();
                e->kind = ExprKind::Call;
                e->callKind = CallKind::Constructor;
                e->owner = ins.type;
                e->desc = ins.type;
                if (ins.hasInit) {
                    for (size_t k = 0; k < ins.initArgs.size(); ++k) {
                        std::string t = (k < ins.initMethod.params.size()) ? ins.initMethod.params[k] : "";
                        e->args.push_back(resCoerced(ins.initArgs[k], t));
                    }
                }
                return e;
            }
            auto e = std::make_shared<Expr>();
            e->kind = ExprKind::NewArray;
            e->desc = ins.type;
            if (ins.dataIndex >= 0 && ins.dataIndex < static_cast<int>(ir.arrays.size())) {
                const ArrayData& ad = ir.arrays[ins.dataIndex];
                std::string elem = ins.type;
                if (!elem.empty() && elem[0] == '[') elem = elem.substr(1);
                for (int64_t v : ad.values) e->args.push_back(arrayElementLiteral(v, elem));
            } else {
                e->dims.push_back(coerce(res(ins.a), "I", ctx.hierarchy));
            }
            return e;
        }
        case OpCategory::FieldGet: {
            auto e = std::make_shared<Expr>();
            e->kind = ExprKind::Field;
            e->owner = ins.field.owner;
            e->name = ins.field.name;
            e->desc = ins.field.type;
            if (!isStaticOp(ins.op)) e->obj = res(ins.a);
            return e;
        }
        case OpCategory::ArrayGet: {
            auto e = std::make_shared<Expr>();
            e->kind = ExprKind::Array;
            e->obj = res(ins.a);
            e->rhs = coerce(res(ins.b), "I", ctx.hierarchy);
            e->desc = opResultType(ins.op);
            return e;
        }
        case OpCategory::Invoke: {
            auto e = std::make_shared<Expr>();
            e->kind = ExprKind::Call;
            e->owner = ins.method.owner;
            e->name = ins.method.name;
            e->desc = ins.method.ret;
            bool isStatic = (ins.op == Op::InvokeStatic || ins.op == Op::InvokeStaticRange);
            size_t argOff = isStatic ? 0 : 1;
            if (ins.op == Op::InvokeSuper || ins.op == Op::InvokeSuperRange) {
                e->callKind = CallKind::Super;
            } else if (isStatic) {
                e->callKind = CallKind::Static;
            } else if (ins.op == Op::InvokeInterface || ins.op == Op::InvokeInterfaceRange) {
                e->callKind = CallKind::Interface;
            } else if (ins.op == Op::InvokeDirect || ins.op == Op::InvokeDirectRange) {
                e->callKind = CallKind::Special;
            } else {
                e->callKind = CallKind::Virtual;
            }
            if (!isStatic && !ins.regs.empty()) {
                e->obj = coerce(res(ins.regs[0]), ins.method.owner, ctx.hierarchy);
            }
            for (size_t k = 0; k < ins.method.params.size() && k + argOff < ins.regs.size(); ++k) {
                e->args.push_back(resCoerced(ins.regs[k + argOff], ins.method.params[k]));
            }
            for (size_t k = ins.method.params.size(); k + argOff < ins.regs.size(); ++k) {
                e->args.push_back(res(ins.regs[k + argOff]));
            }
            return e;
        }
        case OpCategory::InstanceOf: {
            auto e = std::make_shared<Expr>();
            e->kind = ExprKind::InstanceOf;
            e->obj = res(ins.a);
            e->desc = "Z";
            return e;
        }
        case OpCategory::Compare: {
            ExprPtr l = res(ins.a), r = res(ins.b);
            if (ins.op == Op::CmpLong) {
                auto inner = std::make_shared<Expr>();
                inner->kind = ExprKind::Cond;
                inner->desc = "I";
                inner->cond = makeBinary("==", l, r, "Z");
                inner->lhs = makeInt(0);
                inner->rhs = makeInt(1);
                auto outer = std::make_shared<Expr>();
                outer->kind = ExprKind::Cond;
                outer->desc = "I";
                outer->cond = makeBinary("<", l, r, "Z");
                outer->lhs = makeInt(-1);
                outer->rhs = inner;
                return outer;
            }
            bool isG = (ins.op == Op::CmpgFloat || ins.op == Op::CmpgDouble);
            bool isDouble = (ins.op == Op::CmpgDouble || ins.op == Op::CmplDouble);
            auto e = std::make_shared<Expr>();
            e->kind = ExprKind::Call;
            e->callKind = CallKind::Static;
            e->owner = isDouble ? "Ljava/lang/Double;" : "Ljava/lang/Float;";
            e->name = "compare";
            e->desc = "I";
            e->args = {l, r};
            if (isG) return makeUnary("-", e, "I");
            return e;
        }
        case OpCategory::Unary: {
            if (ins.op == Op::ArrayLength) {
                auto e = std::make_shared<Expr>();
                e->kind = ExprKind::ArrayLength;
                e->obj = res(ins.a);
                e->desc = "I";
                return e;
            }
            const char* op = opOperator(ins.op);
            ExprPtr x = res(ins.a);
            std::string rt = opResultType(ins.op) ? opResultType(ins.op) : "";
            if (op && ((std::strcmp(op, "~") == 0) || (std::strcmp(op, "-") == 0))) {
                return makeUnary(op, coerce(x, rt.empty() ? wdesc : rt, ctx.hierarchy), wdesc);
            }
            // Conversion op: int-to-byte, long-to-double, etc.
            if (rt.size() == 1) return makeCast(coerce(x, rt, ctx.hierarchy), rt);
            return makeCast(x, wdesc);
        }
        case OpCategory::Binary: {
            const char* op = opOperator(ins.op);
            const char* at = opAccessType(ins.op);
            std::string operandType = at ? at : "";
            ExprPtr l, r;
            if (info.is2Addr) {
                l = res(ins.dst);
                r = res(ins.b);
            } else if (info.isLit) {
                l = res(ins.a);
                r = literalForConst(Insn{ins.op, -1, -1, -1, {}, ins.lit}, operandType);
            } else {
                l = res(ins.a);
                r = res(ins.b);
            }
            if (!operandType.empty()) {
                l = coerce(l, operandType, ctx.hierarchy);
                r = coerce(r, operandType, ctx.hierarchy);
            }
            if (ins.op == Op::RsubInt || ins.op == Op::RsubIntLit8) {
                std::swap(l, r);
            }
            return makeBinary(op ? op : "+", l, r, wdesc);
        }
        case OpCategory::CheckCast:
            return makeCast(res(ins.a), ins.type);
        default:
            break;
    }
    return makeRaw("/* unsupported */ 0", wdesc);
}

ExprPtr conditionExpr(MethodContext& ctx, int insnIdx, std::map<int, PendingVal>& pending) {
    const Insn& ins = ctx.ir->insns[insnIdx];
    auto res = [&](int r) { return ctx.resolveReg(r, insnIdx, pending); };
    switch (ins.op) {
        case Op::IfEq: return makeBinary("==", res(ins.a), res(ins.b), "Z");
        case Op::IfNe: return makeBinary("!=", res(ins.a), res(ins.b), "Z");
        case Op::IfLt: return makeBinary("<", res(ins.a), res(ins.b), "Z");
        case Op::IfGe: return makeBinary(">=", res(ins.a), res(ins.b), "Z");
        case Op::IfGt: return makeBinary(">", res(ins.a), res(ins.b), "Z");
        case Op::IfLe: return makeBinary("<=", res(ins.a), res(ins.b), "Z");
        case Op::IfEqz: {
            ExprPtr x = res(ins.a);
            if (x->desc == "Z") return makeUnary("!", x, "Z");
            if (x->desc.size() > 1) return makeBinary("==", x, makeNull(), "Z");
            return makeBinary("==", x, makeInt(0), "Z");
        }
        case Op::IfNez: {
            ExprPtr x = res(ins.a);
            if (x->desc == "Z") return x;
            if (x->desc.size() > 1) return makeBinary("!=", x, makeNull(), "Z");
            return makeBinary("!=", x, makeInt(0), "Z");
        }
        case Op::IfLtz: return makeBinary("<", res(ins.a), makeInt(0), "Z");
        case Op::IfGez: return makeBinary(">=", res(ins.a), makeInt(0), "Z");
        case Op::IfGtz: return makeBinary(">", res(ins.a), makeInt(0), "Z");
        case Op::IfLez: return makeBinary("<=", res(ins.a), makeInt(0), "Z");
        default: return makeInt(0);
    }
}

ExprPtr switchExpr(MethodContext& ctx, int insnIdx, std::map<int, PendingVal>& pending) {
    const Insn& ins = ctx.ir->insns[insnIdx];
    return ctx.resolveReg(ins.a, insnIdx, pending);
}

void recoverBlockExpressions(MethodContext& ctx, int blockId) {
    MethodIR& ir = *ctx.ir;
    const Block& blk = ctx.cfg.block(blockId);
    auto& stmts = ctx.blockStmts[blockId];
    auto& pending = ctx.blockPending[blockId];
    stmts.clear();
    pending.clear();
    std::set<int> blockLabels;
    for (const auto& kv : ir.labels) {
        if (kv.second >= blk.begin && kv.second < blk.end) blockLabels.insert(kv.second);
    }

    // Determine inline decisions for single-def webs
    std::map<int, int> useCount;
    std::map<int, int> useBlock;
    std::map<int, int> usePos;
    for (int i = 0; i < static_cast<int>(ir.insns.size()); ++i) {
        for (int r : insnSrcRegs(ir.insns[i])) {
            auto it = ctx.regWebAt[i].find(r);
            if (it == ctx.regWebAt[i].end() || it->second < 0) continue;
            int w = it->second;
            if (w >= static_cast<int>(ctx.webs.size())) continue;
            const Web& web = ctx.webs[w];
            if (web.defs.size() == 1 && web.defs[0] >= 0) {
                useCount[web.defs[0]]++;
                useBlock[web.defs[0]] = ctx.cfg.blockOfInsn(i);
                usePos[web.defs[0]] = i;
            }
        }
    }

    for (int i = blk.begin; i < blk.end; ++i) {
        const Insn& ins = ir.insns[i];
        const OpInfo& info = opInfo(ins.op);
        if (ins.op == Op::Nop) continue;
        // CheckCast refines the pending expression in place
        if (ins.op == Op::CheckCast) {
            auto it = pending.find(ins.a);
            if (it != pending.end() && !it->second.materialized) {
                it->second.expr = makeCast(it->second.expr, ins.type);
            }
            continue;
        }
        // Branch/switch/return/throw terminators are handled by the structurer
        if (info.category == OpCategory::Branch || info.category == OpCategory::Switch ||
            info.category == OpCategory::Return || info.category == OpCategory::Throw) {
            continue;
        }
        // Catch variable declaration is emitted by the catch clause
        if (ins.op == Op::MoveException && ctx.catchVarName.count(i)) {
            pending[ins.dst] = {makeVar(ctx.catchVarName[i]), i, false, true};
            continue;
        }
        int d = ctx.defReg[i];
        if (d >= 0) {
            ExprPtr e = exprForDef(ctx, i, pending);
            int w = (i < static_cast<int>(ctx.defToWeb.size())) ? ctx.defToWeb[i] : -1;
            bool isSimpleInline = (w >= 0 && w < static_cast<int>(ctx.webs.size()) &&
                                   !ctx.webs[w].isParam && !ctx.webs[w].isThis &&
                                   !ctx.webs[w].isCatch && ctx.webs[w].defs.size() == 1);
            bool effect = exprHasEffect(e);
            bool canInline = false;
            if (isSimpleInline && !effect) {
                canInline = true;
            } else if (isSimpleInline && useCount[i] == 1 && useBlock[i] == blockId &&
                       usePos[i] > i && usePos[i] < blk.end) {
                bool blocked = false;
                for (int k = i + 1; k < usePos[i]; ++k) {
                    if (ctx.sideEffectInsns.count(k) || blockLabels.count(k)) { blocked = true; break; }
                }
                canInline = !blocked;
            }
            ctx.inlineDef[i] = canInline;
            if (canInline) {
                pending[d] = {e, i, effect, false};
            } else {
                std::string vname = (w >= 0 && w < static_cast<int>(ctx.webs.size()))
                                        ? ctx.webs[w].name : ctx.varOf(d, i);
                std::string wdesc = (w >= 0 && w < static_cast<int>(ctx.webs.size())) ? ctx.webs[w].desc : "";
                ExprPtr rhs = coerce(e, wdesc, ctx.hierarchy);
                stmts.push_back(makeAssign(makeVar(vname), rhs, i, i + 1));
                pending[d] = {makeVar(vname), i, false, true};
            }
            continue;
        }
        // Non-def side-effecting statements
        auto res = [&](int r) { return ctx.resolveReg(r, i, pending); };
        auto resCoerced = [&](int r, const std::string& t) { return coerce(res(r), t, ctx.hierarchy); };
        if (info.category == OpCategory::FieldPut && ins.field.valid) {
            bool isStatic = isStaticOp(ins.op);
            auto e = std::make_shared<Expr>();
            e->kind = ExprKind::Field;
            e->owner = ins.field.owner;
            e->name = ins.field.name;
            e->desc = ins.field.type;
            if (!isStatic) e->obj = res(ins.b);
            ExprPtr rhs = coerce(res(ins.a), ins.field.type, ctx.hierarchy);
            stmts.push_back(makeAssign(e, rhs, i, i + 1));
        } else if (info.category == OpCategory::ArrayPut) {
            if (ins.regs.size() > 2) {
                auto e = std::make_shared<Expr>();
                e->kind = ExprKind::Array;
                e->obj = res(ins.a);
                e->rhs = coerce(res(ins.regs[2]), "I", ctx.hierarchy);
                e->desc = opAccessType(ins.op);
                stmts.push_back(makeAssign(e, coerce(res(ins.b), e->desc, ctx.hierarchy), i, i + 1));
            }
        } else if (info.category == OpCategory::Invoke) {
            ExprPtr e = exprForDef(ctx, i, pending);
            if (e->kind == ExprKind::Call) {
                if (e->name == "<init>" && !ins.regs.empty()) {
                    int recv = ins.regs[0];
                    auto wit = ctx.regWebAt[i].find(recv);
                    bool isThis = (wit != ctx.regWebAt[i].end() && wit->second >= 0 &&
                                   wit->second < static_cast<int>(ctx.webs.size()) &&
                                   ctx.webs[wit->second].isThis);
                    if (isThis) {
                        e->callKind = (ins.method.owner == ctx.cls->desc)
                                          ? CallKind::ThisConstructor : CallKind::SuperConstructor;
                        e->obj.reset();
                        stmts.push_back(makeExprStmt(e, i, i + 1));
                    } else {
                        stmts.push_back(makeComment("/* direct constructor call */"));
                    }
                } else {
                    stmts.push_back(makeExprStmt(e, i, i + 1));
                }
            }
        } else if (info.category == OpCategory::Monitor) {
            stmts.push_back(makeComment(std::string("/* ") + (ins.op == Op::MonitorEnter ? "monitorenter" : "monitorexit") + " */"));
        } else if (ins.op == Op::FillArrayData) {
            // handled by normalized new-array
        } else if (ins.op == Op::MoveResult || ins.op == Op::MoveResultWide ||
                   ins.op == Op::MoveResultObject) {
            // normalized away
        }
    }
}

}  // namespace s2j
