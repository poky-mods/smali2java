#include <cassert>
#include <cstdio>
#include <fstream>
#include <string>

#include "s2j/converter.hpp"
#include "s2j/descriptor.hpp"
#include "s2j/parser.hpp"
#include "s2j/writer.hpp"

using namespace s2j;

static void testDescriptor() {
    std::vector<std::string> params;
    std::string ret;
    assert(parseMethodSignature("(ILjava/lang/String;[Z)Ljava/util/List;", params, ret));
    assert(params.size() == 3);
    assert(params[0] == "I");
    assert(params[1] == "Ljava/lang/String;");
    assert(params[2] == "[Z");
    assert(ret == "Ljava/util/List;");
    assert(typeWordCount("J") == 2);
    assert(typeWordCount("D") == 2);
    assert(typeWordCount("I") == 1);
    assert(baseType("[[Ljava/lang/String;") == "Ljava/lang/String;");
    assert(arrayDimension("[[I") == 2);
    assert(className("Ll/A3;") == "l.A3");
    assert(isPrimitive("Z"));
    assert(!isPrimitive("Ljava/lang/Object;"));
}

static void testParser() {
    const std::string src = R"(.class public Ll/Foo;
.super Ljava/lang/Object;
.source "Foo.java"

.field private count:I

.method public constructor <init>()V
    .registers 1
    invoke-direct {p0}, Ljava/lang/Object;-><init>()V
    return-void
.end method

.method public foo(I)I
    .registers 4
    const/4 v0, 0x1
    if-eq p1, v0, :cond_0
    return p1
    :cond_0
    add-int v1, p1, v0
    return v1
.end method
)";
    ClassDecl cls;
    Diagnostics diag;
    assert(parseSmali(src, "Foo.smali", cls, diag));
    assert(cls.desc == "Ll/Foo;");
    assert(cls.superClass == "Ljava/lang/Object;");
    assert(cls.fields.size() == 1);
    assert(cls.methods.size() == 2);
    assert(cls.methods[1].params.size() == 1);
    assert(cls.methods[1].ret == "I");
    assert(diag.errorCount() == 0);
}

static std::string decompile(const std::string& src, const std::string& path) {
    Smali2Java::Options opts;
    opts.verbose = false;
    opts.overwrite = true;
    opts.writeDiagnostics = false;
    Smali2Java conv(opts);
    std::string out;
    assert(conv.convertText(src, path, out));
    return out;
}

static void testDecompileArithmetic() {
    const std::string src = R"(.class public Ll/Math;
.super Ljava/lang/Object;
.source "Math.java"

.method public add(II)I
    .registers 3
    add-int v0, p1, p2
    return v0
.end method
)";
    std::string out = decompile(src, "Math.smali");
    std::printf("--- arithmetic ---\n%s\n", out.c_str());
    assert(out.find("public class Math") != std::string::npos);
    assert(out.find("return p1 + p2;") != std::string::npos);
}

static void testDecompileBranch() {
    const std::string src = R"(.class public Ll/Branch;
.super Ljava/lang/Object;
.source "Branch.java"

.method public max(II)I
    .registers 3
    if-ge p1, p2, :cond_0
    return p1
    :cond_0
    return p2
.end method
)";
    std::string out = decompile(src, "Branch.smali");
    std::printf("--- branch ---\n%s\n", out.c_str());
    assert(out.find("if (p1 >= p2)") != std::string::npos);
    assert(out.find("return p2;") != std::string::npos);
    assert(out.find("return p1;") != std::string::npos);
}

static void testDecompileLoop() {
    const std::string src = R"(.class public Ll/Loop;
.super Ljava/lang/Object;
.source "Loop.java"

.method public sum(I)I
    .registers 4
    const/4 v0, 0
    const/4 v1, 0
    :goto_0
    if-ge v1, p1, :cond_0
    return v0
    :cond_0
    add-int v0, v0, v1
    add-int/lit8 v1, v1, 0x1
    goto :goto_0
.end method
)";
    std::string out = decompile(src, "Loop.smali");
    std::printf("--- loop ---\n%s\n", out.c_str());
    assert(out.find("while (") != std::string::npos);
    assert(out.find("return v0;") != std::string::npos);
}

int main() {
    testDescriptor();
    testParser();
    testDecompileArithmetic();
    testDecompileBranch();
    testDecompileLoop();
    std::puts("ALL TESTS PASSED");
    return 0;
}
