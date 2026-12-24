#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace s2j {

struct FieldRef {
    std::string owner;  // "Ljava/lang/String;"
    std::string name;
    std::string type;   // descriptor
    bool valid = false;
};

struct MethodRef {
    std::string owner;
    std::string name;
    std::string ret;
    std::vector<std::string> params;
    bool valid = false;
};

struct Descriptor {
    enum Kind { Void, Primitive, Object, Array, Unknown };
    Kind kind = Unknown;
    std::string value;  // primitive letter, object descriptor "L...;", or array element descriptor

    bool valid() const { return kind != Unknown; }
    bool isWide() const { return kind == Primitive && (value == "J" || value == "D"); }
    int words() const { return isWide() ? 2 : 1; }
};

Descriptor parseDescriptor(const std::string& s);
bool isDescriptor(const std::string& s);
int typeWordCount(const std::string& desc);
std::string descriptorFromInternalName(const std::string& internal);
std::string internalNameFromDescriptor(const std::string& desc);

// Parse "Lfoo/Bar;->name:I" or "[I->name:Lfoo;" etc.
bool parseFieldRef(const std::string& s, FieldRef& out);
// Parse "Lfoo/Bar;->method(I[Ljava/lang/String;)V"
bool parseMethodRef(const std::string& s, MethodRef& out);
// Parse "(I[Ljava/lang/String;)V" into params and return descriptor
bool parseMethodProto(const std::string& s, std::vector<std::string>& params, std::string& ret);

// Parse parameters of a .method declaration: "(ILjava/lang/String;)V"
bool parseMethodSignature(const std::string& s, std::vector<std::string>& params, std::string& ret);

// Smali string literal decoding (input includes surrounding quotes)
std::string decodeSmaliString(const std::string& raw);
std::string escapeJavaString(const std::string& s);

// Parse an integer/long/float/double literal used by smali instructions.
struct NumericLiteral {
    int64_t bits = 0;
    double fp = 0.0;
    bool isFloat = false;
    bool isDouble = false;
    bool isLong = false;
};
bool parseNumericLiteral(const std::string& s, NumericLiteral& out);

std::vector<std::string> splitTopLevel(const std::string& s, char delim = ',');

}  // namespace s2j
