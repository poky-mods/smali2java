#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "s2j/descriptor.hpp"
#include "s2j/opcodes.hpp"

namespace s2j {

struct Insn {
    Op op = Op::Invalid;
    int dst = -1;
    int a = -1;
    int b = -1;
    std::vector<int> regs;       // invoke / filled-new-array register list
    int64_t lit = 0;
    double fp = 0.0;
    bool isFP = false;           // literal holds IEEE bits for float/double
    std::string str;             // string literal or label name
    std::string type;            // type descriptor
    FieldRef field;
    MethodRef method;
    std::string proto;           // invoke-polymorphic / invoke-custom extra ref
    int target = -1;             // resolved insn index for branch target
    int dataIndex = -1;          // index into switches / arrays
    bool hasInit = false;        // new-instance followed by <init>
    std::vector<int> initArgs;   // arguments to <init> (excluding receiver)
    MethodRef initMethod;
    int line = 0;
};

struct SwitchData {
    bool packed = true;
    int64_t firstKey = 0;
    std::vector<int64_t> keys;
    std::vector<std::string> labels;
    std::vector<int> targets;    // resolved insn indices
};

struct ArrayData {
    int width = 4;
    std::vector<int64_t> values;
};

struct TryEntry {
    int start = 0;               // instruction index (inclusive)
    int end = 0;                 // instruction index (exclusive)
    int handler = 0;             // instruction index
    std::string type;            // descriptor, empty for catchall
    bool catchAll = false;
};

struct MethodIR {
    int registers = 0;
    int paramStart = 0;                 // absolute register index of first parameter
    std::vector<int> paramRegs;         // absolute register index of each parameter word
    int thisReg = -1;
    std::vector<Insn> insns;
    std::map<std::string, int> labels;  // label -> insn index
    std::map<std::string, int> dataLabels;  // data label -> index into switches/arrays
    std::vector<SwitchData> switches;
    std::vector<ArrayData> arrays;
    std::vector<TryEntry> tries;
};

}  // namespace s2j
