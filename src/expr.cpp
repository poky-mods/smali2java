#include "s2j/expr.hpp"

#include <cmath>
#include <cstdio>

#include "s2j/descriptor.hpp"

namespace s2j {

namespace {
int operatorPrecedence(const std::string& op) {
    if (op == "||") return 3;
    if (op == "&&") return 4;
    if (op == "|") return 5;
    if (op == "^") return 6;
    if (op == "&") return 7;
    if (op == "==" || op == "!=") return 8;
    if (op == "<" || op == ">" || op == "<=" || op == ">=" || op == "instanceof") return 9;
    if (op == "<<" || op == ">>" || op == ">>>") return 10;
    if (op == "+" || op == "-") return 11;
    if (op == "*" || op == "/" || op == "%") return 12;
    return 0;
}

bool nonAssociative(const std::string& op) {
    return op == "-" || op == "/" || op == "%" || op == "<<" || op == ">>" || op == ">>>";
}

std::string formatDouble(double v, bool asFloat) {
    if (std::isnan(v)) return asFloat ? "Float.NaN" : "Double.NaN";
    if (std::isinf(v)) {
        if (v < 0) return asFloat ? "Float.NEGATIVE_INFINITY" : "Double.NEGATIVE_INFINITY";
        return asFloat ? "Float.POSITIVE_INFINITY" : "Double.POSITIVE_INFINITY";
    }
    char buf[64];
    snprintf(buf, sizeof(buf), asFloat ? "%.9g" : "%.17g", v);
    std::string s(buf);
    if (s.find('.') == std::string::npos && s.find('e') == std::string::npos && s.find('E') == std::string::npos) {
        s += ".0";
    }
    if (asFloat) s += "f";
    return s;
}

std::string printExpr(const Expr* e, const TypeFormatter& fmt, int parentPrec, bool rightSide);

std::string printArgs(const std::vector<ExprPtr>& args, const TypeFormatter& fmt) {
    std::string s;
    for (size_t i = 0; i < args.size(); ++i) {
        if (i) s += ", ";
        s += printExpr(args[i].get(), fmt, 1, false);
    }
    return s;
}

std::string printExpr(const Expr* e, const TypeFormatter& fmt, int parentPrec, bool rightSide) {
    if (!e) return "null";
    std::string s;
    int prec = 15;
    switch (e->kind) {
        case ExprKind::Const:
            switch (e->constKind) {
                case ConstKind::Int: s = std::to_string(e->ival); break;
                case ConstKind::Long: s = std::to_string(e->ival) + "L"; break;
                case ConstKind::Float: s = formatDouble(e->dval, true); break;
                case ConstKind::Double: s = formatDouble(e->dval, false); break;
                case ConstKind::Bool: s = e->ival ? "true" : "false"; break;
                case ConstKind::String: s = escapeJavaString(e->sval); break;
                case ConstKind::Null: s = "null"; break;
                case ConstKind::Class: s = fmt.type(e->desc) + ".class"; break;
            }
            prec = 15;
            break;
        case ExprKind::Var:
            s = e->name;
            prec = 15;
            break;
        case ExprKind::This:
            s = "this";
            prec = 15;
            break;
        case ExprKind::Raw:
            s = e->sval;
            prec = 15;
            break;
        case ExprKind::Field: {
            std::string obj = e->obj ? printExpr(e->obj.get(), fmt, 14, false) : fmt.className(e->owner);
            if (e->obj && e->obj->kind == ExprKind::This) obj = "this";
            s = obj + "." + e->name;
            prec = 14;
            break;
        }
        case ExprKind::Array: {
            std::string obj = printExpr(e->obj.get(), fmt, 14, false);
            std::string idx = printExpr(e->rhs.get(), fmt, 1, false);
            s = obj + "[" + idx + "]";
            prec = 14;
            break;
        }
        case ExprKind::Call: {
            if (e->callKind == CallKind::Constructor) {
                s = "new " + fmt.className(e->owner) + "(" + printArgs(e->args, fmt) + ")";
            } else if (e->callKind == CallKind::SuperConstructor) {
                s = "super(" + printArgs(e->args, fmt) + ")";
            } else if (e->callKind == CallKind::ThisConstructor) {
                s = "this(" + printArgs(e->args, fmt) + ")";
            } else {
                std::string head;
                if (e->callKind == CallKind::Static) {
                    head = fmt.className(e->owner) + "." + e->name;
                } else if (e->callKind == CallKind::Super) {
                    head = "super." + e->name;
                } else {
                    std::string obj = e->obj ? printExpr(e->obj.get(), fmt, 14, false) : "this";
                    if (e->obj && e->obj->kind == ExprKind::This) obj = "";
                    else obj += ".";
                    head = obj + e->name;
                }
                s = head + "(" + printArgs(e->args, fmt) + ")";
            }
            prec = 14;
            break;
        }
        case ExprKind::NewArray: {
            std::string base = fmt.type(e->desc);
            size_t p = base.find('[');
            if (p == std::string::npos) {
                s = "new " + base;
            } else {
                std::string prefix = base.substr(0, p);
                if (!e->args.empty()) {
                    s = "new " + prefix + "[]{" + printArgs(e->args, fmt) + "}" + base.substr(p + 2);
                } else {
                    s = "new " + prefix;
                    for (const auto& d : e->dims) s += "[" + printExpr(d.get(), fmt, 1, false) + "]";
                    size_t consumed = p + 2 + 2 * e->dims.size();
                    if (consumed <= base.size()) s += base.substr(consumed);
                }
            }
            prec = 15;
            break;
        }
        case ExprKind::Cast:
            s = "(" + fmt.type(e->desc) + ") " + printExpr(e->obj.get(), fmt, 13, false);
            prec = 13;
            break;
        case ExprKind::InstanceOf:
            s = printExpr(e->obj.get(), fmt, 10, false) + " instanceof " + fmt.type(e->desc);
            prec = 9;
            break;
        case ExprKind::Unary:
            s = e->op + printExpr(e->obj.get(), fmt, 13, false);
            prec = 13;
            break;
        case ExprKind::Binary: {
            prec = operatorPrecedence(e->op);
            if (prec == 0) prec = 11;
            int lhsPrec = (e->op == "<<" || e->op == ">>" || e->op == ">>>") ? 11 : prec;
            std::string lhs = printExpr(e->lhs.get(), fmt, lhsPrec, false);
            int rhsPrec = prec + (rightSide && nonAssociative(e->op) ? 1 : 0);
            std::string rhs = printExpr(e->rhs.get(), fmt, rhsPrec, false);
            s = lhs + " " + e->op + " " + rhs;
            break;
        }
        case ExprKind::Cond:
            prec = 2;
            s = printExpr(e->cond.get(), fmt, 3, false) + " ? " +
                printExpr(e->lhs.get(), fmt, 2, false) + " : " +
                printExpr(e->rhs.get(), fmt, 2, false);
            break;
        case ExprKind::ArrayLength:
            s = printExpr(e->obj.get(), fmt, 14, false) + ".length";
            prec = 14;
            break;
    }
    if (prec < parentPrec || (rightSide && prec == parentPrec && nonAssociative(e->op))) {
        return "(" + s + ")";
    }
    return s;
}
}  // namespace

int Expr::precedence() const {
    switch (kind) {
        case ExprKind::Cond: return 2;
        case ExprKind::Binary: return operatorPrecedence(op);
        case ExprKind::Unary: case ExprKind::Cast: return 13;
        case ExprKind::Field: case ExprKind::Array: case ExprKind::Call:
        case ExprKind::ArrayLength: return 14;
        default: return 15;
    }
}

std::string Expr::toString(const TypeFormatter& fmt) const {
    return printExpr(this, fmt, 1, false);
}

}  // namespace s2j
