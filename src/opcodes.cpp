#include "s2j/opcodes.hpp"

#include <unordered_map>
#include <vector>

namespace s2j {

namespace {
enum Flag : unsigned {
    F_DST = 1u << 0,
    F_LIT = 1u << 1,
    F_STR = 1u << 2,
    F_TYPE = 1u << 3,
    F_FIELD = 1u << 4,
    F_METHOD = 1u << 5,
    F_BRANCH = 1u << 6,
    F_SWITCH = 1u << 7,
    F_ARRAYDATA = 1u << 8,
    F_RANGE = 1u << 9,
    F_WIDE = 1u << 10,
    F_2ADDR = 1u << 11,
    F_LITOP = 1u << 12,
};

struct Table {
    std::vector<OpInfo> byOp;
    std::unordered_map<std::string, Op> byName;

    Table() : byOp(static_cast<size_t>(Op::Unknown) + 1) {
        auto add = [&](Op op, const char* name, OpCategory cat, int src, unsigned f = 0) {
            OpInfo info;
            info.op = op;
            info.name = name;
            info.category = cat;
            info.srcRegs = src;
            info.hasDst = (f & F_DST) != 0;
            info.hasLit = (f & F_LIT) != 0;
            info.hasString = (f & F_STR) != 0;
            info.hasType = (f & F_TYPE) != 0;
            info.hasField = (f & F_FIELD) != 0;
            info.hasMethod = (f & F_METHOD) != 0;
            info.hasBranch = (f & F_BRANCH) != 0;
            info.hasSwitch = (f & F_SWITCH) != 0;
            info.hasArrayData = (f & F_ARRAYDATA) != 0;
            info.isRange = (f & F_RANGE) != 0;
            info.isWide = (f & F_WIDE) != 0;
            info.is2Addr = (f & F_2ADDR) != 0;
            info.isLit = (f & F_LITOP) != 0;
            byOp[static_cast<size_t>(op)] = info;
            byName[name] = op;
        };

        using C = OpCategory;
        add(Op::Nop, "nop", C::Nop, 0);
        add(Op::Move, "move", C::Move, 1, F_DST);
        add(Op::MoveFrom16, "move/from16", C::Move, 1, F_DST);
        add(Op::Move16, "move/16", C::Move, 1, F_DST);
        add(Op::MoveWide, "move-wide", C::Move, 1, F_DST | F_WIDE);
        add(Op::MoveWideFrom16, "move-wide/from16", C::Move, 1, F_DST | F_WIDE);
        add(Op::MoveWide16, "move-wide/16", C::Move, 1, F_DST | F_WIDE);
        add(Op::MoveObject, "move-object", C::Move, 1, F_DST);
        add(Op::MoveObjectFrom16, "move-object/from16", C::Move, 1, F_DST);
        add(Op::MoveObject16, "move-object/16", C::Move, 1, F_DST);
        add(Op::MoveResult, "move-result", C::MoveResult, 0, F_DST);
        add(Op::MoveResultWide, "move-result-wide", C::MoveResult, 0, F_DST | F_WIDE);
        add(Op::MoveResultObject, "move-result-object", C::MoveResult, 0, F_DST);
        add(Op::MoveException, "move-exception", C::MoveResult, 0, F_DST);

        add(Op::ReturnVoid, "return-void", C::Return, 0);
        add(Op::Return, "return", C::Return, 1);
        add(Op::ReturnWide, "return-wide", C::Return, 1, F_WIDE);
        add(Op::ReturnObject, "return-object", C::Return, 1);

        add(Op::Const4, "const/4", C::Const, 0, F_DST | F_LIT);
        add(Op::Const16, "const/16", C::Const, 0, F_DST | F_LIT);
        add(Op::Const, "const", C::Const, 0, F_DST | F_LIT);
        add(Op::ConstHigh16, "const/high16", C::Const, 0, F_DST | F_LIT);
        add(Op::ConstWide16, "const-wide/16", C::Const, 0, F_DST | F_LIT | F_WIDE);
        add(Op::ConstWide32, "const-wide/32", C::Const, 0, F_DST | F_LIT | F_WIDE);
        add(Op::ConstWide, "const-wide", C::Const, 0, F_DST | F_LIT | F_WIDE);
        add(Op::ConstWideHigh16, "const-wide/high16", C::Const, 0, F_DST | F_LIT | F_WIDE);
        add(Op::ConstString, "const-string", C::Const, 0, F_DST | F_STR);
        add(Op::ConstStringJumbo, "const-string/jumbo", C::Const, 0, F_DST | F_STR);
        add(Op::ConstClass, "const-class", C::Const, 0, F_DST | F_TYPE);
        add(Op::ConstMethodHandle, "const-method-handle", C::Const, 0, F_DST | F_METHOD);
        add(Op::ConstMethodType, "const-method-type", C::Const, 0, F_DST | F_METHOD);

        add(Op::MonitorEnter, "monitor-enter", C::Monitor, 1);
        add(Op::MonitorExit, "monitor-exit", C::Monitor, 1);
        add(Op::CheckCast, "check-cast", C::CheckCast, 1, F_DST | F_TYPE);
        add(Op::InstanceOf, "instance-of", C::InstanceOf, 1, F_DST | F_TYPE);
        add(Op::ArrayLength, "array-length", C::Unary, 1, F_DST);
        add(Op::NewInstance, "new-instance", C::New, 0, F_DST | F_TYPE);
        add(Op::NewArray, "new-array", C::New, 1, F_DST | F_TYPE);
        add(Op::FilledNewArray, "filled-new-array", C::New, 0, F_TYPE);
        add(Op::FilledNewArrayRange, "filled-new-array/range", C::New, 0, F_TYPE | F_RANGE);
        add(Op::FillArrayData, "fill-array-data", C::Other, 1, F_ARRAYDATA);

        add(Op::Throw, "throw", C::Throw, 1);
        add(Op::Goto, "goto", C::Branch, 0, F_BRANCH);
        add(Op::Goto16, "goto/16", C::Branch, 0, F_BRANCH);
        add(Op::Goto32, "goto/32", C::Branch, 0, F_BRANCH);
        add(Op::PackedSwitch, "packed-switch", C::Switch, 1, F_SWITCH);
        add(Op::SparseSwitch, "sparse-switch", C::Switch, 1, F_SWITCH);

        add(Op::IfEq, "if-eq", C::Branch, 2, F_BRANCH);
        add(Op::IfNe, "if-ne", C::Branch, 2, F_BRANCH);
        add(Op::IfLt, "if-lt", C::Branch, 2, F_BRANCH);
        add(Op::IfGe, "if-ge", C::Branch, 2, F_BRANCH);
        add(Op::IfGt, "if-gt", C::Branch, 2, F_BRANCH);
        add(Op::IfLe, "if-le", C::Branch, 2, F_BRANCH);
        add(Op::IfEqz, "if-eqz", C::Branch, 1, F_BRANCH);
        add(Op::IfNez, "if-nez", C::Branch, 1, F_BRANCH);
        add(Op::IfLtz, "if-ltz", C::Branch, 1, F_BRANCH);
        add(Op::IfGez, "if-gez", C::Branch, 1, F_BRANCH);
        add(Op::IfGtz, "if-gtz", C::Branch, 1, F_BRANCH);
        add(Op::IfLez, "if-lez", C::Branch, 1, F_BRANCH);

        add(Op::CmplFloat, "cmpl-float", C::Compare, 2, F_DST);
        add(Op::CmpgFloat, "cmpg-float", C::Compare, 2, F_DST);
        add(Op::CmplDouble, "cmpl-double", C::Compare, 2, F_DST | F_WIDE);
        add(Op::CmpgDouble, "cmpg-double", C::Compare, 2, F_DST | F_WIDE);
        add(Op::CmpLong, "cmp-long", C::Compare, 2, F_DST | F_WIDE);

        const char* aget[] = {"aget", "aget-wide", "aget-object", "aget-boolean", "aget-byte", "aget-char", "aget-short"};
        Op agetOps[] = {Op::Aget, Op::AgetWide, Op::AgetObject, Op::AgetBoolean, Op::AgetByte, Op::AgetChar, Op::AgetShort};
        for (int i = 0; i < 7; ++i) add(agetOps[i], aget[i], C::ArrayGet, 2, F_DST | (i == 1 ? F_WIDE : 0));
        const char* aput[] = {"aput", "aput-wide", "aput-object", "aput-boolean", "aput-byte", "aput-char", "aput-short"};
        Op aputOps[] = {Op::Aput, Op::AputWide, Op::AputObject, Op::AputBoolean, Op::AputByte, Op::AputChar, Op::AputShort};
        for (int i = 0; i < 7; ++i) add(aputOps[i], aput[i], C::ArrayPut, 3, (i == 1 ? F_WIDE : 0));

        const char* iget[] = {"iget", "iget-wide", "iget-object", "iget-boolean", "iget-byte", "iget-char", "iget-short"};
        Op igetOps[] = {Op::Iget, Op::IgetWide, Op::IgetObject, Op::IgetBoolean, Op::IgetByte, Op::IgetChar, Op::IgetShort};
        for (int i = 0; i < 7; ++i) add(igetOps[i], iget[i], C::FieldGet, 1, F_DST | F_FIELD | (i == 1 ? F_WIDE : 0));
        const char* iput[] = {"iput", "iput-wide", "iput-object", "iput-boolean", "iput-byte", "iput-char", "iput-short"};
        Op iputOps[] = {Op::Iput, Op::IputWide, Op::IputObject, Op::IputBoolean, Op::IputByte, Op::IputChar, Op::IputShort};
        for (int i = 0; i < 7; ++i) add(iputOps[i], iput[i], C::FieldPut, 2, F_FIELD | (i == 1 ? F_WIDE : 0));

        const char* sget[] = {"sget", "sget-wide", "sget-object", "sget-boolean", "sget-byte", "sget-char", "sget-short"};
        Op sgetOps[] = {Op::Sget, Op::SgetWide, Op::SgetObject, Op::SgetBoolean, Op::SgetByte, Op::SgetChar, Op::SgetShort};
        for (int i = 0; i < 7; ++i) add(sgetOps[i], sget[i], C::FieldGet, 0, F_DST | F_FIELD | (i == 1 ? F_WIDE : 0));
        const char* sput[] = {"sput", "sput-wide", "sput-object", "sput-boolean", "sput-byte", "sput-char", "sput-short"};
        Op sputOps[] = {Op::Sput, Op::SputWide, Op::SputObject, Op::SputBoolean, Op::SputByte, Op::SputChar, Op::SputShort};
        for (int i = 0; i < 7; ++i) add(sputOps[i], sput[i], C::FieldPut, 1, F_FIELD | (i == 1 ? F_WIDE : 0));

        const char* inv[] = {"invoke-virtual", "invoke-super", "invoke-direct", "invoke-static", "invoke-interface"};
        Op invOps[] = {Op::InvokeVirtual, Op::InvokeSuper, Op::InvokeDirect, Op::InvokeStatic, Op::InvokeInterface};
        for (int i = 0; i < 5; ++i) add(invOps[i], inv[i], C::Invoke, 0, F_METHOD);
        const char* invR[] = {"invoke-virtual/range", "invoke-super/range", "invoke-direct/range", "invoke-static/range", "invoke-interface/range"};
        Op invROps[] = {Op::InvokeVirtualRange, Op::InvokeSuperRange, Op::InvokeDirectRange, Op::InvokeStaticRange, Op::InvokeInterfaceRange};
        for (int i = 0; i < 5; ++i) add(invROps[i], invR[i], C::Invoke, 0, F_METHOD | F_RANGE);
        add(Op::InvokePolymorphic, "invoke-polymorphic", C::Invoke, 0, F_METHOD | F_TYPE);
        add(Op::InvokePolymorphicRange, "invoke-polymorphic/range", C::Invoke, 0, F_METHOD | F_TYPE | F_RANGE);
        add(Op::InvokeCustom, "invoke-custom", C::Invoke, 0, F_METHOD);
        add(Op::InvokeCustomRange, "invoke-custom/range", C::Invoke, 0, F_METHOD | F_RANGE);

        const char* un[] = {"neg-int", "not-int", "neg-long", "not-long", "neg-float", "neg-double",
                            "int-to-long", "int-to-float", "int-to-double", "long-to-int", "long-to-float", "long-to-double",
                            "float-to-int", "float-to-long", "float-to-double", "double-to-int", "double-to-long", "double-to-float",
                            "int-to-byte", "int-to-char", "int-to-short"};
        Op unOps[] = {Op::NegInt, Op::NotInt, Op::NegLong, Op::NotLong, Op::NegFloat, Op::NegDouble,
                      Op::IntToLong, Op::IntToFloat, Op::IntToDouble, Op::LongToInt, Op::LongToFloat, Op::LongToDouble,
                      Op::FloatToInt, Op::FloatToLong, Op::FloatToDouble, Op::DoubleToInt, Op::DoubleToLong, Op::DoubleToFloat,
                      Op::IntToByte, Op::IntToChar, Op::IntToShort};
        for (int i = 0; i < 21; ++i) {
            bool wide = (i >= 2 && i <= 5) || (i >= 9 && i <= 11) || (i >= 15 && i <= 16);
            add(unOps[i], un[i], C::Unary, 1, F_DST | (wide ? F_WIDE : 0));
        }

        const char* bin[] = {"add-int", "sub-int", "mul-int", "div-int", "rem-int", "and-int", "or-int", "xor-int", "shl-int", "shr-int", "ushr-int",
                             "add-long", "sub-long", "mul-long", "div-long", "rem-long", "and-long", "or-long", "xor-long", "shl-long", "shr-long", "ushr-long",
                             "add-float", "sub-float", "mul-float", "div-float", "rem-float",
                             "add-double", "sub-double", "mul-double", "div-double", "rem-double"};
        Op binOps[] = {Op::AddInt, Op::SubInt, Op::MulInt, Op::DivInt, Op::RemInt, Op::AndInt, Op::OrInt, Op::XorInt, Op::ShlInt, Op::ShrInt, Op::UshrInt,
                       Op::AddLong, Op::SubLong, Op::MulLong, Op::DivLong, Op::RemLong, Op::AndLong, Op::OrLong, Op::XorLong, Op::ShlLong, Op::ShrLong, Op::UshrLong,
                       Op::AddFloat, Op::SubFloat, Op::MulFloat, Op::DivFloat, Op::RemFloat,
                       Op::AddDouble, Op::SubDouble, Op::MulDouble, Op::DivDouble, Op::RemDouble};
        for (int i = 0; i < 32; ++i) {
            bool wide = (i >= 11 && i <= 21) || (i >= 27);
            add(binOps[i], bin[i], C::Binary, 2, F_DST | (wide ? F_WIDE : 0));
        }

        const char* bin2[] = {"add-int/2addr", "sub-int/2addr", "mul-int/2addr", "div-int/2addr", "rem-int/2addr", "and-int/2addr", "or-int/2addr", "xor-int/2addr", "shl-int/2addr", "shr-int/2addr", "ushr-int/2addr",
                              "add-long/2addr", "sub-long/2addr", "mul-long/2addr", "div-long/2addr", "rem-long/2addr", "and-long/2addr", "or-long/2addr", "xor-long/2addr", "shl-long/2addr", "shr-long/2addr", "ushr-long/2addr",
                              "add-float/2addr", "sub-float/2addr", "mul-float/2addr", "div-float/2addr", "rem-float/2addr",
                              "add-double/2addr", "sub-double/2addr", "mul-double/2addr", "div-double/2addr", "rem-double/2addr"};
        Op bin2Ops[] = {Op::AddInt2Addr, Op::SubInt2Addr, Op::MulInt2Addr, Op::DivInt2Addr, Op::RemInt2Addr, Op::AndInt2Addr, Op::OrInt2Addr, Op::XorInt2Addr, Op::ShlInt2Addr, Op::ShrInt2Addr, Op::UshrInt2Addr,
                        Op::AddLong2Addr, Op::SubLong2Addr, Op::MulLong2Addr, Op::DivLong2Addr, Op::RemLong2Addr, Op::AndLong2Addr, Op::OrLong2Addr, Op::XorLong2Addr, Op::ShlLong2Addr, Op::ShrLong2Addr, Op::UshrLong2Addr,
                        Op::AddFloat2Addr, Op::SubFloat2Addr, Op::MulFloat2Addr, Op::DivFloat2Addr, Op::RemFloat2Addr,
                        Op::AddDouble2Addr, Op::SubDouble2Addr, Op::MulDouble2Addr, Op::DivDouble2Addr, Op::RemDouble2Addr};
        for (int i = 0; i < 32; ++i) {
            bool wide = (i >= 11 && i <= 21) || (i >= 27);
            add(bin2Ops[i], bin2[i], C::Binary, 2, F_DST | F_2ADDR | F_LITOP | (wide ? F_WIDE : 0));
        }

        add(Op::RsubInt, "rsub-int", C::Binary, 2, F_DST | F_LITOP);
        const char* l16[] = {"add-int/lit16", "sub-int/lit16", "mul-int/lit16", "div-int/lit16", "rem-int/lit16", "and-int/lit16", "or-int/lit16", "xor-int/lit16"};
        Op l16Ops[] = {Op::AddIntLit16, Op::SubIntLit16, Op::MulIntLit16, Op::DivIntLit16, Op::RemIntLit16, Op::AndIntLit16, Op::OrIntLit16, Op::XorIntLit16};
        for (int i = 0; i < 8; ++i) add(l16Ops[i], l16[i], C::Binary, 1, F_DST | F_LIT | F_LITOP);
        const char* l8[] = {"add-int/lit8", "sub-int/lit8", "mul-int/lit8", "div-int/lit8", "rem-int/lit8", "and-int/lit8", "or-int/lit8", "xor-int/lit8",
                            "shl-int/lit8", "shr-int/lit8", "ushr-int/lit8", "rsub-int/lit8"};
        Op l8Ops[] = {Op::AddIntLit8, Op::SubIntLit8, Op::MulIntLit8, Op::DivIntLit8, Op::RemIntLit8, Op::AndIntLit8, Op::OrIntLit8, Op::XorIntLit8,
                      Op::ShlIntLit8, Op::ShrIntLit8, Op::UshrIntLit8, Op::RsubIntLit8};
        for (int i = 0; i < 12; ++i) add(l8Ops[i], l8[i], C::Binary, 1, F_DST | F_LIT | F_LITOP);
    }
};

const Table& table() {
    static Table t;
    return t;
}
}  // namespace

const OpInfo& opInfo(Op op) {
    static const OpInfo invalid{};
    size_t idx = static_cast<size_t>(op);
    if (idx >= table().byOp.size()) return invalid;
    return table().byOp[idx];
}

Op opcodeFromName(const std::string& name) {
    auto it = table().byName.find(name);
    return it == table().byName.end() ? Op::Unknown : it->second;
}

const char* opOperator(Op op) {
    switch (op) {
        case Op::AddInt: case Op::AddLong: case Op::AddFloat: case Op::AddDouble:
        case Op::AddInt2Addr: case Op::AddLong2Addr: case Op::AddFloat2Addr: case Op::AddDouble2Addr:
        case Op::AddIntLit16: case Op::AddIntLit8: return "+";
        case Op::SubInt: case Op::SubLong: case Op::SubFloat: case Op::SubDouble:
        case Op::SubInt2Addr: case Op::SubLong2Addr: case Op::SubFloat2Addr: case Op::SubDouble2Addr:
        case Op::SubIntLit16: case Op::SubIntLit8: return "-";
        case Op::RsubInt: case Op::RsubIntLit8: return "-";
        case Op::MulInt: case Op::MulLong: case Op::MulFloat: case Op::MulDouble:
        case Op::MulInt2Addr: case Op::MulLong2Addr: case Op::MulFloat2Addr: case Op::MulDouble2Addr:
        case Op::MulIntLit16: case Op::MulIntLit8: return "*";
        case Op::DivInt: case Op::DivLong: case Op::DivFloat: case Op::DivDouble:
        case Op::DivInt2Addr: case Op::DivLong2Addr: case Op::DivFloat2Addr: case Op::DivDouble2Addr:
        case Op::DivIntLit16: case Op::DivIntLit8: return "/";
        case Op::RemInt: case Op::RemLong: case Op::RemFloat: case Op::RemDouble:
        case Op::RemInt2Addr: case Op::RemLong2Addr: case Op::RemFloat2Addr: case Op::RemDouble2Addr:
        case Op::RemIntLit16: case Op::RemIntLit8: return "%";
        case Op::AndInt: case Op::AndLong: case Op::AndInt2Addr: case Op::AndLong2Addr:
        case Op::AndIntLit16: case Op::AndIntLit8: return "&";
        case Op::OrInt: case Op::OrLong: case Op::OrInt2Addr: case Op::OrLong2Addr:
        case Op::OrIntLit16: case Op::OrIntLit8: return "|";
        case Op::XorInt: case Op::XorLong: case Op::XorInt2Addr: case Op::XorLong2Addr:
        case Op::XorIntLit16: case Op::XorIntLit8: return "^";
        case Op::ShlInt: case Op::ShlLong: case Op::ShlInt2Addr: case Op::ShlLong2Addr:
        case Op::ShlIntLit8: return "<<";
        case Op::ShrInt: case Op::ShrLong: case Op::ShrInt2Addr: case Op::ShrLong2Addr:
        case Op::ShrIntLit8: return ">>";
        case Op::UshrInt: case Op::UshrLong: case Op::UshrInt2Addr: case Op::UshrLong2Addr:
        case Op::UshrIntLit8: return ">>>";
        default: return "";
    }
}

const char* opResultType(Op op) {
    switch (op) {
        case Op::NegLong: case Op::NotLong: case Op::IntToLong: case Op::FloatToLong: case Op::DoubleToLong:
        case Op::AddLong: case Op::SubLong: case Op::MulLong: case Op::DivLong: case Op::RemLong:
        case Op::AndLong: case Op::OrLong: case Op::XorLong: case Op::ShlLong: case Op::ShrLong: case Op::UshrLong:
        case Op::AddLong2Addr: case Op::SubLong2Addr: case Op::MulLong2Addr: case Op::DivLong2Addr: case Op::RemLong2Addr:
        case Op::AndLong2Addr: case Op::OrLong2Addr: case Op::XorLong2Addr: case Op::ShlLong2Addr: case Op::ShrLong2Addr: case Op::UshrLong2Addr:
        case Op::NegFloat: case Op::IntToFloat: case Op::LongToFloat: case Op::DoubleToFloat:
        case Op::AddFloat: case Op::SubFloat: case Op::MulFloat: case Op::DivFloat: case Op::RemFloat:
        case Op::AddFloat2Addr: case Op::SubFloat2Addr: case Op::MulFloat2Addr: case Op::DivFloat2Addr: case Op::RemFloat2Addr:
            return "F";
        case Op::NegDouble: case Op::IntToDouble: case Op::LongToDouble: case Op::FloatToDouble:
        case Op::AddDouble: case Op::SubDouble: case Op::MulDouble: case Op::DivDouble: case Op::RemDouble:
        case Op::AddDouble2Addr: case Op::SubDouble2Addr: case Op::MulDouble2Addr: case Op::DivDouble2Addr: case Op::RemDouble2Addr:
            return "D";
        case Op::CmplFloat: case Op::CmpgFloat: case Op::CmplDouble: case Op::CmpgDouble:
        case Op::CmpLong: return "I";
        case Op::IntToByte: return "B";
        case Op::IntToChar: return "C";
        case Op::IntToShort: return "S";
        case Op::ArrayLength: case Op::InstanceOf: return "I";
        default: return "I";
    }
}

const char* opAccessType(Op op) {
    switch (op) {
        case Op::AgetWide: case Op::AputWide: case Op::IgetWide: case Op::IputWide:
        case Op::SgetWide: case Op::SputWide: return "J";
        case Op::AgetObject: case Op::AputObject: case Op::IgetObject: case Op::IputObject:
        case Op::SgetObject: case Op::SputObject: return "Ljava/lang/Object;";
        case Op::AgetBoolean: case Op::AputBoolean: case Op::IgetBoolean: case Op::IputBoolean:
        case Op::SgetBoolean: case Op::SputBoolean: return "Z";
        case Op::AgetByte: case Op::AputByte: case Op::IgetByte: case Op::IputByte:
        case Op::SgetByte: case Op::SputByte: return "B";
        case Op::AgetChar: case Op::AputChar: case Op::IgetChar: case Op::IputChar:
        case Op::SgetChar: case Op::SputChar: return "C";
        case Op::AgetShort: case Op::AputShort: case Op::IgetShort: case Op::IputShort:
        case Op::SgetShort: case Op::SputShort: return "S";
        default: return "I";
    }
}

}  // namespace s2j
