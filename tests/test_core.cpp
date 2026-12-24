#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "s2j/cfg.hpp"
#include "s2j/converter.hpp"
#include "s2j/descriptor.hpp"
#include "s2j/diagnostics.hpp"
#include "s2j/opcodes.hpp"
#include "s2j/parser.hpp"
#include "s2j/types.hpp"
#include "s2j/writer.hpp"

using namespace s2j;

// Never compiled out, even in Release builds (-DNDEBUG).
#define CHECK(cond)                                                            \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::fprintf(stderr, "CHECK FAILED %s:%d: %s\n", __FILE__,         \
                         __LINE__, #cond);                                     \
            std::abort();                                                      \
        }                                                                      \
    } while (0)

#define STEP(name) std::fprintf(stderr, "[test_core] %s\n", name)

static std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

static void testDescriptors() {
    Descriptor d = parseDescriptor("Ljava/lang/String;");
    assert(d.kind == Descriptor::Object);
    assert(d.value == "Ljava/lang/String;");
    assert(d.words() == 1);
    assert(parseDescriptor("J").isWide());
    assert(parseDescriptor("J").words() == 2);
    assert(parseDescriptor("[I").kind == Descriptor::Array);
    assert(parseDescriptor("V").kind == Descriptor::Void);

    std::vector<std::string> params;
    std::string ret;
    assert(parseMethodSignature("(ILjava/lang/String;J)V", params, ret));
    assert(params.size() == 3);
    assert(params[0] == "I" && params[1] == "Ljava/lang/String;" && params[2] == "J");
    assert(ret == "V");

    MethodRef mr;
    assert(parseMethodRef("Ldemo/Calculator;->add(II)I", mr));
    assert(mr.owner == "Ldemo/Calculator;" && mr.name == "add" && mr.params.size() == 2 && mr.ret == "I");

    FieldRef fr;
    assert(parseFieldRef("Ldemo/Calculator;->base:I", fr));
    assert(fr.owner == "Ldemo/Calculator;" && fr.name == "base" && fr.type == "I");

    assert(escapeJavaString("a\"b\\c\n") == "a\\\"b\\\\c\\n");
    NumericLiteral lit;
    assert(parseNumericLiteral("0x10", lit) && lit.bits == 16);
    assert(parseNumericLiteral("-42", lit) && lit.bits == -42);
}

static void testOpcodes() {
    assert(opcodeFromName("add-int") == Op::AddInt);
    assert(opcodeFromName("invoke-virtual") == Op::InvokeVirtual);
    assert(opcodeFromName("move-result-object") == Op::MoveResultObject);
    assert(opcodeFromName("not-a-real-opcode") == Op::Unknown);
    assert(opInfo(Op::AddInt).category == OpCategory::Binary);
    assert(opInfo(Op::AddInt).hasDst);
    assert(opInfo(Op::AddLong).isWide);
    assert(opInfo(Op::InvokeStatic).hasMethod);
    assert(opInfo(Op::IfEq).hasBranch);
    assert(std::string(opOperator(Op::AddInt)) == "+");
    assert(std::string(opOperator(Op::SubInt)) == "-");
    assert(std::string(opOperator(Op::MulInt)) == "*");
}

static void testParserAndCFG() {
    Diagnostics diag;
    ClassDecl cls;
    assert(parseSmali(readFile("tests/fixtures/demo/Calculator.smali"), "Calculator.smali", cls, diag));
    assert(cls.desc == "Ldemo/Calculator;");
    assert(cls.fields.size() == 1);
    assert(cls.methods.size() == 4);
    assert(diag.errors() == 0);

    const MethodDecl& sumTo = cls.methods[2];
    assert(sumTo.name == "sumTo");
    assert(sumTo.ir.insns.size() >= 6);
    CFG cfg;
    cfg.build(sumTo.ir);
    cfg.computeDominators();
    cfg.computePostDominators();
    assert(cfg.size() >= 3);
    assert(cfg.entry() == 0);
    assert(cfg.blockOfInsn(0) == 0);

    auto toks = tokenizeLine("const-string v0, \"hello, world\" # comment");
    assert(toks.size() == 4);
    assert(toks[3] == "\"hello, world\"");
}

static void testConversion() {
    std::error_code ec;
    std::filesystem::remove_all("/tmp/s2j-test-out", ec);
    Smali2Java conv;
    assert(conv.convertDirectory("tests/fixtures", "/tmp/s2j-test-out"));
    std::string java = readFile("/tmp/s2j-test-out/demo/Calculator.java");
    assert(java.find("package demo;") != std::string::npos);
    assert(java.find("public class Calculator") != std::string::npos);
    assert(java.find("public Calculator(int p0)") != std::string::npos);
    assert(java.find("super();") != std::string::npos);
    assert(java.find("this.base = p0;") != std::string::npos);
    assert(java.find("p1 + p2") != std::string::npos);
    assert(java.find("while (") != std::string::npos || java.find("for (") != std::string::npos);
    assert(java.find("try {") != std::string::npos);
    assert(java.find("catch (NumberFormatException") != std::string::npos);
}

int main() {
    std::puts("[t] descriptors");
    testDescriptors();
    std::puts("[t] opcodes");
    testOpcodes();
    std::puts("[t] parser+cfg");
    testParserAndCFG();
    std::puts("[t] conversion");
    testConversion();
    std::puts("all tests passed");
    return 0;
}
