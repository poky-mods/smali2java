#pragma once

#include <string>

namespace s2j {

enum class Op {
    Invalid = 0,
    Nop,
    // moves
    Move, MoveFrom16, Move16,
    MoveWide, MoveWideFrom16, MoveWide16,
    MoveObject, MoveObjectFrom16, MoveObject16,
    MoveResult, MoveResultWide, MoveResultObject, MoveException,
    // returns
    ReturnVoid, Return, ReturnWide, ReturnObject,
    // constants
    Const4, Const16, Const, ConstHigh16,
    ConstWide16, ConstWide32, ConstWide, ConstWideHigh16,
    ConstString, ConstStringJumbo, ConstClass,
    ConstMethodHandle, ConstMethodType,
    // monitor / types / arrays
    MonitorEnter, MonitorExit, CheckCast, InstanceOf, ArrayLength,
    NewInstance, NewArray, FilledNewArray, FilledNewArrayRange, FillArrayData,
    // throw / branches
    Throw, Goto, Goto16, Goto32, PackedSwitch, SparseSwitch,
    IfEq, IfNe, IfLt, IfGe, IfGt, IfLe,
    IfEqz, IfNez, IfLtz, IfGez, IfGtz, IfLez,
    // compare
    CmplFloat, CmpgFloat, CmplDouble, CmpgDouble, CmpLong,
    // aget / aput
    Aget, AgetWide, AgetObject, AgetBoolean, AgetByte, AgetChar, AgetShort,
    Aput, AputWide, AputObject, AputBoolean, AputByte, AputChar, AputShort,
    // iget / iput
    Iget, IgetWide, IgetObject, IgetBoolean, IgetByte, IgetChar, IgetShort,
    Iput, IputWide, IputObject, IputBoolean, IputByte, IputChar, IputShort,
    // sget / sput
    Sget, SgetWide, SgetObject, SgetBoolean, SgetByte, SgetChar, SgetShort,
    Sput, SputWide, SputObject, SputBoolean, SputByte, SputChar, SputShort,
    // invokes
    InvokeVirtual, InvokeSuper, InvokeDirect, InvokeStatic, InvokeInterface,
    InvokeVirtualRange, InvokeSuperRange, InvokeDirectRange, InvokeStaticRange, InvokeInterfaceRange,
    InvokePolymorphic, InvokePolymorphicRange, InvokeCustom, InvokeCustomRange,
    // unary conversions
    NegInt, NotInt, NegLong, NotLong, NegFloat, NegDouble,
    IntToLong, IntToFloat, IntToDouble,
    LongToInt, LongToFloat, LongToDouble,
    FloatToInt, FloatToLong, FloatToDouble,
    DoubleToInt, DoubleToLong, DoubleToFloat,
    IntToByte, IntToChar, IntToShort,
    // binary int
    AddInt, SubInt, MulInt, DivInt, RemInt, AndInt, OrInt, XorInt, ShlInt, ShrInt, UshrInt,
    // binary long
    AddLong, SubLong, MulLong, DivLong, RemLong, AndLong, OrLong, XorLong, ShlLong, ShrLong, UshrLong,
    // binary float
    AddFloat, SubFloat, MulFloat, DivFloat, RemFloat,
    // binary double
    AddDouble, SubDouble, MulDouble, DivDouble, RemDouble,
    // 2addr
    AddInt2Addr, SubInt2Addr, MulInt2Addr, DivInt2Addr, RemInt2Addr, AndInt2Addr, OrInt2Addr, XorInt2Addr, ShlInt2Addr, ShrInt2Addr, UshrInt2Addr,
    AddLong2Addr, SubLong2Addr, MulLong2Addr, DivLong2Addr, RemLong2Addr, AndLong2Addr, OrLong2Addr, XorLong2Addr, ShlLong2Addr, ShrLong2Addr, UshrLong2Addr,
    AddFloat2Addr, SubFloat2Addr, MulFloat2Addr, DivFloat2Addr, RemFloat2Addr,
    AddDouble2Addr, SubDouble2Addr, MulDouble2Addr, DivDouble2Addr, RemDouble2Addr,
    // literal binary
    RsubInt,
    AddIntLit16, SubIntLit16, MulIntLit16, DivIntLit16, RemIntLit16, AndIntLit16, OrIntLit16, XorIntLit16,
    AddIntLit8, SubIntLit8, MulIntLit8, DivIntLit8, RemIntLit8, AndIntLit8, OrIntLit8, XorIntLit8,
    ShlIntLit8, ShrIntLit8, UshrIntLit8, RsubIntLit8,

    Unknown
};

enum class OpCategory {
    Other,
    Nop,
    Move,
    MoveResult,
    Return,
    Const,
    Branch,
    Switch,
    FieldGet,
    FieldPut,
    Invoke,
    Unary,
    Binary,
    Compare,
    ArrayGet,
    ArrayPut,
    New,
    CheckCast,
    InstanceOf,
    Monitor,
    Throw
};

struct OpInfo {
    Op op = Op::Invalid;
    const char* name = "";
    OpCategory category = OpCategory::Other;
    int srcRegs = 0;     // number of explicit source registers (excluding invoke args)
    bool hasDst = false;
    bool hasLit = false;
    bool hasString = false;
    bool hasType = false;
    bool hasField = false;
    bool hasMethod = false;
    bool hasBranch = false;
    bool hasSwitch = false;
    bool hasArrayData = false;
    bool isRange = false;
    bool isWide = false;
    bool is2Addr = false;
    bool isLit = false;
};

const OpInfo& opInfo(Op op);
Op opcodeFromName(const std::string& name);
// Java operator for arithmetic/comparison opcodes; "" if none
const char* opOperator(Op op);
// Result primitive type descriptor for unary / binary / aget / field ops
const char* opResultType(Op op);
// Element type descriptor for aget*/aput* and iget*/iput*/sget*/sput*
const char* opAccessType(Op op);

}  // namespace s2j
