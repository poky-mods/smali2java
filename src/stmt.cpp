#include "s2j/stmt.hpp"

#include <sstream>

namespace s2j {

static void indentTo(std::string& out, int indent) {
    out.append(static_cast<size_t>(indent) * 4, ' ');
}

void writeStmts(const std::vector<StmtPtr>& stmts, const TypeFormatter& fmt, std::string& out, int indent);

void writeStmt(const StmtPtr& s, const TypeFormatter& fmt, std::string& out, int indent) {
    if (!s) return;
    indentTo(out, indent);
    switch (s->kind) {
        case StmtKind::Empty:
            out += ";\n";
            break;
        case StmtKind::Comment:
            out += "// " + s->text + "\n";
            break;
        case StmtKind::Label:
            out += s->name + ": ;\n";
            break;
        case StmtKind::Block:
            out += "{\n";
            writeStmts(s->body, fmt, out, indent + 1);
            indentTo(out, indent);
            out += "}\n";
            break;
        case StmtKind::ExprStmt:
            if (s->expr) out += s->expr->toString(fmt);
            out += ";\n";
            break;
        case StmtKind::LocalDecl:
            out += fmt.type(s->desc) + " " + s->name;
            if (s->rhs) out += " = " + s->rhs->toString(fmt);
            out += ";\n";
            break;
        case StmtKind::Assign:
            if (s->expr) out += s->expr->toString(fmt) + " = ";
            if (s->rhs) out += s->rhs->toString(fmt);
            out += ";\n";
            break;
        case StmtKind::If:
            out += "if (" + (s->expr ? s->expr->toString(fmt) : "false") + ") {\n";
            writeStmts(s->body, fmt, out, indent + 1);
            indentTo(out, indent);
            out += "}";
            if (!s->elseBody.empty()) {
                out += " else {\n";
                writeStmts(s->elseBody, fmt, out, indent + 1);
                indentTo(out, indent);
                out += "}";
            }
            out += "\n";
            break;
        case StmtKind::While:
            out += "while (" + (s->expr ? s->expr->toString(fmt) : "true") + ") {\n";
            writeStmts(s->body, fmt, out, indent + 1);
            indentTo(out, indent);
            out += "}\n";
            break;
        case StmtKind::DoWhile:
            out += "do {\n";
            writeStmts(s->body, fmt, out, indent + 1);
            indentTo(out, indent);
            out += "} while (" + (s->expr ? s->expr->toString(fmt) : "false") + ");\n";
            break;
        case StmtKind::Switch:
            out += "switch (" + (s->expr ? s->expr->toString(fmt) : "0") + ") {\n";
            for (const auto& c : s->cases) {
                if (c.isDefault) {
                    indentTo(out, indent + 1);
                    out += "default:\n";
                } else {
                    for (size_t i = 0; i < c.keys.size(); ++i) {
                        indentTo(out, indent + 1);
                        out += "case " + std::to_string(c.keys[i]) + ":\n";
                    }
                }
                writeStmts(c.body, fmt, out, indent + 2);
                bool terminated = !c.body.empty() &&
                    (c.body.back()->kind == StmtKind::Break ||
                     c.body.back()->kind == StmtKind::Continue ||
                     c.body.back()->kind == StmtKind::Return ||
                     c.body.back()->kind == StmtKind::Throw);
                if (!terminated) {
                    indentTo(out, indent + 2);
                    out += "break;\n";
                }
            }
            indentTo(out, indent);
            out += "}\n";
            break;
        case StmtKind::Try:
            out += "try {\n";
            writeStmts(s->body, fmt, out, indent + 1);
            indentTo(out, indent);
            out += "}";
            for (const auto& c : s->catches) {
                out += " catch (" + fmt.type(c.type) + " " + c.var + ") {\n";
                writeStmts(c.body, fmt, out, indent + 1);
                indentTo(out, indent);
                out += "}";
            }
            if (!s->finallyBody.empty()) {
                out += " finally {\n";
                writeStmts(s->finallyBody, fmt, out, indent + 1);
                indentTo(out, indent);
                out += "}";
            }
            out += "\n";
            break;
        case StmtKind::Return:
            out += "return";
            if (s->expr) out += " " + s->expr->toString(fmt);
            out += ";\n";
            break;
        case StmtKind::Throw:
            out += "throw " + (s->expr ? s->expr->toString(fmt) : "null") + ";\n";
            break;
        case StmtKind::Break:
            out += "break";
            if (!s->label.empty()) out += " " + s->label;
            out += ";\n";
            break;
        case StmtKind::Continue:
            out += "continue";
            if (!s->label.empty()) out += " " + s->label;
            out += ";\n";
            break;
        case StmtKind::Synchronized:
            out += "synchronized (" + (s->expr ? s->expr->toString(fmt) : "this") + ") {\n";
            writeStmts(s->body, fmt, out, indent + 1);
            indentTo(out, indent);
            out += "}\n";
            break;
    }
}

void writeStmts(const std::vector<StmtPtr>& stmts, const TypeFormatter& fmt, std::string& out, int indent) {
    for (const auto& s : stmts) writeStmt(s, fmt, out, indent);
}

}  // namespace s2j
