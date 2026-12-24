#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace s2j {

class TypeFormatter {
public:
    virtual ~TypeFormatter() = default;
    // Java source name for a type descriptor (e.g. "Ljava/lang/String;" -> "String")
    virtual std::string type(const std::string& desc) const = 0;
    // Java source name for a class descriptor used as a static owner / new target
    virtual std::string className(const std::string& desc) const = 0;
};

struct Expr;
using ExprPtr = std::shared_ptr<Expr>;

enum class ExprKind {
    Const,
    Var,
    This,
    Field,
    Array,
    Call,
    NewArray,
    Cast,
    InstanceOf,
    Unary,
    Binary,
    Cond,
    ArrayLength,
    Raw
};

enum class ConstKind { Int, Long, Float, Double, String, Bool, Null, Class };
enum class CallKind { Static, Virtual, Super, Special, Interface, Constructor, SuperConstructor, ThisConstructor };

struct Expr {
    ExprKind kind = ExprKind::Raw;
    std::string desc;        // resulting type descriptor (best known)
    std::string name;        // Var name, Field name, Call name, or Raw text
    std::string owner;       // Field / Call owner descriptor
    ConstKind constKind = ConstKind::Int;
    int64_t ival = 0;
    double dval = 0.0;
    std::string sval;        // String literal / raw text
    std::string op;          // Unary / Binary operator
    CallKind callKind = CallKind::Virtual;
    ExprPtr obj;             // receiver / array / cast operand / unary operand
    ExprPtr lhs, rhs;        // binary / array index / cond branches
    ExprPtr cond;            // conditional
    std::vector<ExprPtr> args;    // call arguments or array initializer
    std::vector<ExprPtr> dims;    // new-array dimensions
    std::string elemDesc;         // new-array element descriptor

    std::string toString(const TypeFormatter& fmt) const;
    int precedence() const;
};

inline ExprPtr makeVar(const std::string& name, const std::string& desc = "") {
    auto e = std::make_shared<Expr>();
    e->kind = ExprKind::Var;
    e->name = name;
    e->desc = desc;
    return e;
}

inline ExprPtr makeInt(int64_t v) {
    auto e = std::make_shared<Expr>();
    e->kind = ExprKind::Const;
    e->constKind = ConstKind::Int;
    e->ival = v;
    e->desc = "I";
    return e;
}

inline ExprPtr makeLong(int64_t v) {
    auto e = std::make_shared<Expr>();
    e->kind = ExprKind::Const;
    e->constKind = ConstKind::Long;
    e->ival = v;
    e->desc = "J";
    return e;
}

inline ExprPtr makeFloat(double v) {
    auto e = std::make_shared<Expr>();
    e->kind = ExprKind::Const;
    e->constKind = ConstKind::Float;
    e->dval = v;
    e->desc = "F";
    return e;
}

inline ExprPtr makeDouble(double v) {
    auto e = std::make_shared<Expr>();
    e->kind = ExprKind::Const;
    e->constKind = ConstKind::Double;
    e->dval = v;
    e->desc = "D";
    return e;
}

inline ExprPtr makeBool(bool v) {
    auto e = std::make_shared<Expr>();
    e->kind = ExprKind::Const;
    e->constKind = ConstKind::Bool;
    e->ival = v ? 1 : 0;
    e->desc = "Z";
    return e;
}

inline ExprPtr makeString(const std::string& v) {
    auto e = std::make_shared<Expr>();
    e->kind = ExprKind::Const;
    e->constKind = ConstKind::String;
    e->sval = v;
    e->desc = "Ljava/lang/String;";
    return e;
}

inline ExprPtr makeNull(const std::string& desc = "Ljava/lang/Object;") {
    auto e = std::make_shared<Expr>();
    e->kind = ExprKind::Const;
    e->constKind = ConstKind::Null;
    e->desc = desc;
    return e;
}

inline ExprPtr makeRaw(const std::string& text, const std::string& desc = "") {
    auto e = std::make_shared<Expr>();
    e->kind = ExprKind::Raw;
    e->sval = text;
    e->desc = desc;
    return e;
}

inline ExprPtr makeBinary(const std::string& op, ExprPtr l, ExprPtr r, const std::string& desc = "") {
    auto e = std::make_shared<Expr>();
    e->kind = ExprKind::Binary;
    e->op = op;
    e->lhs = std::move(l);
    e->rhs = std::move(r);
    e->desc = desc;
    return e;
}

inline ExprPtr makeUnary(const std::string& op, ExprPtr x, const std::string& desc = "") {
    auto e = std::make_shared<Expr>();
    e->kind = ExprKind::Unary;
    e->op = op;
    e->obj = std::move(x);
    e->desc = desc;
    return e;
}

inline ExprPtr makeCast(ExprPtr x, const std::string& desc) {
    auto e = std::make_shared<Expr>();
    e->kind = ExprKind::Cast;
    e->obj = std::move(x);
    e->desc = desc;
    return e;
}

}  // namespace s2j
