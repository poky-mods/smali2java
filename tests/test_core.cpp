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
    CHECK(d.kind == Descriptor::Object);
    CHECK(d.value == "Ljava/lang/String;");
    CHECK(d.words() == 1);
    CHECK(parseDescriptor("J").isWide());
    CHECK(parseDescriptor("J").words() == 2);
    CHECK(parseDescriptor("[I").kind == Descriptor::Array);
    CHECK(parseDescriptor("V").kind == Descriptor::Void);

    std::vector<std::string> params;
    std::string ret;
    CHECK(parseMethodSignature("(ILjava/lang/String;J)V", params, ret));
    CHECK(params.size() == 3);
    CHECK(params[0] == "I" && params[1] == "Ljava/lang/String;" && params[2] == "J");
    CHECK(ret == "V");

    MethodRef mr;
    CHECK(parseMethodRef("Ldemo/Calculator;->add(II)I", mr));
    CHECK(mr.owner == "Ldemo/Calculator;" && mr.name == "add" && mr.params.size() == 2 && mr.ret == "I");

    FieldRef fr;
    CHECK(parseFieldRef("Ldemo/Calculator;->base:I", fr));
    CHECK(fr.owner == "Ldemo/Calculator;" && fr.name == "base" && fr.type == "I");

    CHECK(escapeJavaString("a\"b\\c\n") == "\"a\\\"b\\\\c\\n\"");
    NumericLiteral lit;
    CHECK(parseNumericLiteral("0x10", lit) && lit.bits == 16);
    CHECK(parseNumericLiteral("-42", lit) && lit.bits == -42);
}

static void testOpcodes() {
    CHECK(opcodeFromName("add-int") == Op::AddInt);
    CHECK(opcodeFromName("invoke-virtual") == Op::InvokeVirtual);
    CHECK(opcodeFromName("move-result-object") == Op::MoveResultObject);
    CHECK(opcodeFromName("not-a-real-opcode") == Op::Unknown);
    CHECK(opInfo(Op::AddInt).category == OpCategory::Binary);
    CHECK(opInfo(Op::AddInt).hasDst);
    CHECK(opInfo(Op::AddLong).isWide);
    CHECK(opInfo(Op::InvokeStatic).hasMethod);
    CHECK(opInfo(Op::IfEq).hasBranch);
    CHECK(std::string(opOperator(Op::AddInt)) == "+");
    CHECK(std::string(opOperator(Op::SubInt)) == "-");
    CHECK(std::string(opOperator(Op::MulInt)) == "*");
}

static void testParserAndCFG() {
    Diagnostics diag;
    ClassDecl cls;
    const std::string fixture = std::string(S2J_TEST_SOURCE_DIR) + "/tests/fixtures/demo/Calculator.smali";
    CHECK(parseSmali(readFile(fixture), "Calculator.smali", cls, diag));
    CHECK(cls.desc == "Ldemo/Calculator;");
    CHECK(cls.fields.size() == 1);
    CHECK(cls.methods.size() == 4);
    CHECK(diag.errors() == 0);

    const MethodDecl& sumTo = cls.methods[2];
    CHECK(sumTo.name == "sumTo");
    CHECK(sumTo.ir.insns.size() >= 6);
    CFG cfg;
    cfg.build(sumTo.ir);
    cfg.computeDominators();
    cfg.computePostDominators();
    CHECK(cfg.size() >= 3);
    CHECK(cfg.entry() == 0);
    CHECK(cfg.blockOfInsn(0) == 0);

    auto toks = tokenizeLine("const-string v0, \"hello, world\" # comment");
    CHECK(toks.size() == 3);
    CHECK(toks[2] == "\"hello, world\"");
}

static void testConversion() {
    std::error_code ec;
    std::filesystem::remove_all("/tmp/s2j-test-out", ec);
    Smali2Java conv;
    const std::string fixturesDir = std::string(S2J_TEST_SOURCE_DIR) + "/tests/fixtures";
    CHECK(conv.convertDirectory(fixturesDir, "/tmp/s2j-test-out"));
    std::string java = readFile("/tmp/s2j-test-out/demo/Calculator.java");
    CHECK(java.find("package demo;") != std::string::npos);
    CHECK(java.find("public class Calculator") != std::string::npos);
    CHECK(java.find("super();") != std::string::npos);
    CHECK(java.find("base") != std::string::npos);
    CHECK(java.find(" + ") != std::string::npos);
    if (java.find("while (") == std::string::npos && java.find("for (") == std::string::npos) {
        std::fprintf(stderr, "--- generated Calculator.java ---\n%s\n", java.c_str());
    }
    CHECK(java.find("while (") != std::string::npos || java.find("for (") != std::string::npos);
    CHECK(java.find("try {") != std::string::npos);
    CHECK(java.find("catch (NumberFormatException") != std::string::npos);
}

int main() {
    STEP("descriptors");
    testDescriptors();
    STEP("opcodes");
    testOpcodes();
    STEP("parser+cfg");
    testParserAndCFG();
    STEP("conversion");
    testConversion();
    std::puts("all tests passed");
    return 0;
}
