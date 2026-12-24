#include "s2j/parser.hpp"

#include <algorithm>
#include <cstdlib>
#include <sstream>

#include "s2j/descriptor.hpp"

namespace s2j {

namespace {

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

// Strip trailing comment starting with '#' outside string literals
std::string stripComment(const std::string& line) {
    bool inStr = false;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (inStr) {
            if (c == '\\' && i + 1 < line.size()) { ++i; continue; }
            if (c == '"') inStr = false;
            continue;
        }
        if (c == '"') inStr = true;
        else if (c == '#') return line.substr(0, i);
    }
    return line;
}

std::vector<std::string> splitWhitespace(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    bool inStr = false;
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (inStr) {
            cur.push_back(c);
            if (c == '\\' && i + 1 < s.size()) { cur.push_back(s[++i]); continue; }
            if (c == '"') inStr = false;
            continue;
        }
        if (c == '"') { inStr = true; cur.push_back(c); continue; }
        if (c == '{') {
            // Capture register / value list as one token, including internal spaces
            if (!cur.empty()) { out.push_back(cur); cur.clear(); }
            std::string grp;
            int depth = 0;
            for (; i < s.size(); ++i) {
                char g = s[i];
                grp.push_back(g);
                if (g == '{') ++depth;
                else if (g == '}') { --depth; if (depth == 0) break; }
            }
            out.push_back(grp);
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r' || c == ',') {
            if (!cur.empty()) { out.push_back(cur); cur.clear(); }
        } else {
            cur.push_back(c);
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

std::string joinTokens(const std::vector<std::string>& t, size_t from) {
    std::string s;
    for (size_t i = from; i < t.size(); ++i) {
        if (i > from) s += " ";
        s += t[i];
    }
    return s;
}

bool parseRegToken(const std::string& tok, int paramStart, int& out) {
    if (tok.size() < 2) return false;
    char kind = tok[0];
    if (kind != 'v' && kind != 'p') return false;
    char* endp = nullptr;
    long n = strtol(tok.c_str() + 1, &endp, 10);
    if (endp == tok.c_str() + 1 || *endp != '\0' || n < 0 || n > 100000) return false;
    out = (kind == 'v') ? static_cast<int>(n) : (paramStart + static_cast<int>(n));
    return true;
}

// Parse "{v0, v1}" or "{vC .. vN}" into a list of register indices
bool parseRegList(const std::string& tok, int paramStart, std::vector<int>& out) {
    out.clear();
    if (tok.size() < 2 || tok.front() != '{' || tok.back() != '}') return false;
    std::string inner = tok.substr(1, tok.size() - 2);
    std::vector<std::string> parts = splitWhitespace(inner);
    std::vector<std::string> items;
    for (auto& p : parts) {
        if (p == "," || p == "..") continue;
        items.push_back(p);
    }
    if (items.size() == 3 && items[1] == "..") {
        int lo, hi;
        if (!parseRegToken(items[0], paramStart, lo) || !parseRegToken(items[2], paramStart, hi)) return false;
        if (hi < lo || hi - lo > 256) return false;
        for (int r = lo; r <= hi; ++r) out.push_back(r);
        return true;
    }
    for (const auto& it : items) {
        int r;
        if (!parseRegToken(it, paramStart, r)) return false;
        out.push_back(r);
    }
    return true;
}

std::string annotationValueText(const std::vector<std::string>& t, size_t from) {
    return joinTokens(t, from);
}

bool parseAnnotationBlock(const std::vector<std::string>& lines, size_t& i,
                          Annotation& ann, const std::string& file, Diagnostics& diag) {
    // lines[i] is ".annotation <vis> <type>"
    auto t = tokenizeLine(lines[i]);
    if (t.size() < 3 || t[0] != ".annotation") return false;
    ann.visibility = t[1];
    ann.type = t[2];
    ++i;
    while (i < lines.size()) {
        auto lt = tokenizeLine(lines[i]);
        if (lt.empty()) { ++i; continue; }
        if (lt[0] == ".end") { ++i; return true; }
        if (lt[0] == ".subannotation") {
            Annotation sub;
            if (parseAnnotationBlock(lines, i, sub, file, diag)) {
                AnnotationValue v;
                v.kind = AnnotationValue::SubAnnotation;
                v.fields = sub.values;
                v.text = sub.type;
                if (lt.size() > 1) {
                    ann.values.push_back({"", v});
                }
            }
            continue;
        }
        size_t eq = 0;
        for (; eq < lt.size(); ++eq) if (lt[eq] == "=") break;
        if (eq == 0 || eq >= lt.size()) {
            // unnamed annotation default value
            AnnotationValue v;
            v.kind = AnnotationValue::Raw;
            v.text = joinTokens(lt, 0);
            ann.values.push_back({"", v});
            ++i;
            continue;
        }
        std::string key = lt[0];
        AnnotationValue v;
        std::string raw = joinTokens(lt, eq + 1);
        v.text = raw;
        if (!raw.empty() && raw.front() == '"') v.kind = AnnotationValue::String;
        else if (raw.find("->") != std::string::npos) v.kind = AnnotationValue::Enum;
        else if (raw.size() >= 2 && (raw[0] == 'L' || raw[0] == '[')) v.kind = AnnotationValue::Type;
        else if (raw == "true" || raw == "false") v.kind = AnnotationValue::Bool;
        else if (!raw.empty() && (isdigit(static_cast<unsigned char>(raw[0])) || raw[0] == '-')) v.kind = AnnotationValue::Number;
        else v.kind = AnnotationValue::Raw;
        ann.values.push_back({key, v});
        ++i;
    }
    diag.warn(file, 0, "unterminated .annotation block");
    return false;
}

struct RawTry {
    int start = -1, end = -1, handler = -1;
    std::string type;
    bool catchAll = false;
};

void parseMethodBody(const std::vector<std::string>& lines, MethodDecl& m, Diagnostics& diag,
                     const std::string& file) {
    MethodIR& ir = m.ir;
    int paramWords = 0;
    bool isStatic = hasFlag(m.flags, "static");
    if (!isStatic) { paramWords += 1; ir.thisReg = 0; }
    for (const auto& p : m.params) paramWords += typeWordCount(p);
    ir.paramRegs.reserve(paramWords);
    for (int i = 0; i < paramWords; ++i) ir.paramRegs.push_back(i);

    int localsCount = -1;
    std::vector<RawTry> rawTries;
    std::vector<std::vector<std::string>> rawTryLabels;
    std::string pendingDataLabel;
    int currentLine = 0;

    // Pass 1: collect .registers / .locals so register conversion is correct
    for (const auto& line : lines) {
        auto t = tokenizeLine(line);
        if (t.empty()) continue;
        if (t[0] == ".registers" && t.size() >= 2) {
            ir.registers = atoi(t[1].c_str());
            break;
        }
        if (t[0] == ".locals" && t.size() >= 2) {
            localsCount = atoi(t[1].c_str());
            break;
        }
    }
    if (ir.registers > 0) {
        ir.paramStart = std::max(0, ir.registers - paramWords);
        if (!isStatic && ir.paramStart < ir.registers) ir.thisReg = ir.paramStart;
        int idx = ir.paramStart;
        for (int i = 0; i < paramWords; ++i) ir.paramRegs[i] = idx++;
    }

    for (size_t li = 0; li < lines.size(); ++li) {
        std::string line = trim(stripComment(lines[li]));
        if (line.empty()) continue;
        auto t = tokenizeLine(line);
        if (t.empty()) continue;
        const std::string& head = t[0];

        if (head[0] == ':') {
            ir.labels[head] = static_cast<int>(ir.insns.size());
            pendingDataLabel = head;
            continue;
        }
        if (head == ".registers" || head == ".locals" || head == ".line" ||
            head == ".prologue" || head == ".param" || head == ".local" ||
            head == ".end" || head == ".restart" || head == ".annotation" ||
            head == ".subannotation") {
            if (head == ".line" && t.size() >= 2) currentLine = atoi(t[1].c_str());
            if (head == ".annotation") {
                Annotation ann;
                parseAnnotationBlock(lines, li, ann, file, diag);
                --li;
            }
            continue;
        }
        if (head == ".catch" || head == ".catchall") {
            RawTry rt;
            rt.catchAll = (head == ".catchall");
            if (!rt.catchAll && t.size() >= 2) rt.type = t[1];
            std::string joined = joinTokens(t, 1);
            size_t lb = joined.find('{');
            size_t rb = joined.find('}');
            if (lb != std::string::npos && rb != std::string::npos) {
                std::string inside = joined.substr(lb + 1, rb - lb - 1);
                auto parts = splitWhitespace(inside);
                std::vector<std::string> labels;
                for (const auto& p : parts) {
                    if (!p.empty() && p[0] == ':') labels.push_back(p);
                }
                size_t colon = joined.find(':', rb);
                if (colon != std::string::npos) labels.push_back(joined.substr(colon));
                if (labels.size() >= 3) {
                    rawTries.push_back(rt);
                    rawTryLabels.push_back(std::move(labels));
                }
            }
            continue;
        }
        if (head == ".packed-switch" || head == ".sparse-switch") {
            SwitchData sd;
            sd.packed = (head == ".packed-switch");
            if (sd.packed && t.size() >= 2) sd.firstKey = strtoll(t[1].c_str(), nullptr, 0);
            int idx = static_cast<int>(ir.switches.size());
            ir.switches.push_back(sd);
            if (!pendingDataLabel.empty()) ir.dataLabels[pendingDataLabel] = idx;
            pendingDataLabel.clear();
            ++li;
            while (li < lines.size()) {
                auto dt = tokenizeLine(lines[li]);
                if (dt.empty()) { ++li; continue; }
                if (dt[0] == ".end") { ++li; break; }
                SwitchData& cur = ir.switches.back();
                if (sd.packed) {
                    if (!dt[0].empty() && dt[0][0] == ':') cur.labels.push_back(dt[0]);
                } else {
                    // "<key> -> :label"
                    for (size_t k = 0; k + 2 < dt.size(); ++k) {
                        if (dt[k + 1] == "->") {
                            cur.keys.push_back(strtoll(dt[k].c_str(), nullptr, 0));
                            cur.labels.push_back(dt[k + 2]);
                            break;
                        }
                    }
                }
                ++li;
            }
            --li;
            continue;
        }
        if (head == ".array-data") {
            ArrayData ad;
            if (t.size() >= 2) ad.width = atoi(t[1].c_str());
            int idx = static_cast<int>(ir.arrays.size());
            ir.arrays.push_back(ad);
            if (!pendingDataLabel.empty()) ir.dataLabels[pendingDataLabel] = idx;
            pendingDataLabel.clear();
            ++li;
            while (li < lines.size()) {
                auto dt = tokenizeLine(lines[li]);
                if (dt.empty()) { ++li; continue; }
                if (dt[0] == ".end") { ++li; break; }
                for (const auto& v : dt) {
                    if (v == ",") continue;
                    NumericLiteral lit;
                    if (parseNumericLiteral(v, lit)) ir.arrays.back().values.push_back(lit.bits);
                }
                ++li;
            }
            --li;
            continue;
        }

        // Instruction
        Op op = opcodeFromName(head);
        if (op == Op::Unknown) {
            diag.warn(file, currentLine, "unknown smali instruction: " + head);
            continue;
        }
        const OpInfo& info = opInfo(op);
        Insn ins;
        ins.op = op;
        ins.line = currentLine;

        // Collect register tokens (either plain tokens or a {...} list)
        std::vector<std::string> nonReg;
        for (size_t k = 1; k < t.size(); ++k) {
            const std::string& tok = t[k];
            if (!tok.empty() && (tok[0] == 'v' || tok[0] == 'p') && tok.size() > 1 &&
                isdigit(static_cast<unsigned char>(tok[1]))) {
                int r;
                if (parseRegToken(tok, ir.paramStart, r)) ins.regs.push_back(r);
            } else if (!tok.empty() && tok[0] == '{') {
                std::vector<int> rl;
                if (parseRegList(tok, ir.paramStart, rl)) {
                    for (int r : rl) ins.regs.push_back(r);
                }
            } else {
                nonReg.push_back(tok);
            }
        }

        if (info.hasLit && !nonReg.empty()) {
            NumericLiteral lit;
            if (parseNumericLiteral(nonReg.back(), lit)) {
                ins.lit = lit.bits;
                ins.fp = lit.fp;
                ins.isFP = lit.isDouble;
                nonReg.pop_back();
            }
        }
        if (info.hasString && !nonReg.empty()) {
            ins.str = decodeSmaliString(nonReg.back());
            nonReg.pop_back();
        } else if ((info.hasBranch || info.hasSwitch || info.hasArrayData) && !nonReg.empty()) {
            ins.str = nonReg.back();
            nonReg.pop_back();
        }
        if (info.hasMethod && !nonReg.empty()) {
            std::string ref = nonReg.back();
            nonReg.pop_back();
            if (op == Op::InvokePolymorphic || op == Op::InvokePolymorphicRange) {
                ins.proto = ref;
                if (!nonReg.empty()) { ref = nonReg.back(); nonReg.pop_back(); }
            }
            if (op == Op::InvokeCustom || op == Op::InvokeCustomRange) {
                ins.proto = ref;
            } else {
                MethodRef mr;
                if (parseMethodRef(ref, mr)) ins.method = mr;
                else diag.warn(file, currentLine, "bad method ref: " + ref);
            }
        }
        if (info.hasField && !nonReg.empty()) {
            FieldRef fr;
            if (parseFieldRef(nonReg.back(), fr)) ins.field = fr;
            else diag.warn(file, currentLine, "bad field ref: " + nonReg.back());
            nonReg.pop_back();
        }
        if (info.hasType && !nonReg.empty()) {
            ins.type = nonReg.back();
            nonReg.pop_back();
        }

        // Assign dst / src registers by category
        const auto& R = ins.regs;
        auto get = [&](size_t i) -> int { return i < R.size() ? R[i] : -1; };
        switch (info.category) {
            case OpCategory::Move:
                ins.dst = get(0); ins.a = get(1); break;
            case OpCategory::MoveResult:
                ins.dst = get(0); break;
            case OpCategory::Return:
                ins.a = get(0); break;
            case OpCategory::Const:
                ins.dst = get(0); break;
            case OpCategory::Monitor:
            case OpCategory::Throw:
                ins.a = get(0); break;
            case OpCategory::CheckCast:
                ins.dst = get(0); ins.a = get(0); break;
            case OpCategory::InstanceOf:
                ins.dst = get(0); ins.a = get(1); break;
            case OpCategory::New:
                if (op == Op::NewArray) { ins.dst = get(0); ins.a = get(1); }
                else ins.dst = get(0);
                break;
            case OpCategory::Switch:
                ins.a = get(0); break;
            case OpCategory::Branch:
                ins.a = get(0); ins.b = get(1); break;
            case OpCategory::Compare:
                ins.dst = get(0); ins.a = get(1); ins.b = get(2); break;
            case OpCategory::ArrayGet:
                ins.dst = get(0); ins.a = get(1); ins.b = get(2); break;
            case OpCategory::ArrayPut:
                ins.a = get(0); ins.b = get(1); break; // index = regs[2]
            case OpCategory::FieldGet:
                ins.dst = get(0); ins.a = get(1); break;
            case OpCategory::FieldPut:
                ins.a = get(0); ins.b = get(1); break;
            case OpCategory::Invoke:
                break; // args in ins.regs
            case OpCategory::Unary:
                ins.dst = get(0); ins.a = get(1); break;
            case OpCategory::Binary:
                ins.dst = get(0); ins.a = get(1); ins.b = get(2); break;
            default:
                if (info.hasDst) ins.dst = get(0);
                if (info.srcRegs > 0) ins.a = get(info.hasDst ? 1 : 0);
                if (info.srcRegs > 1) ins.b = get(info.hasDst ? 2 : 1);
                break;
        }
        // fill-array-data: dst is the array register
        if (op == Op::FillArrayData) ins.a = get(0);

        ir.insns.push_back(std::move(ins));
    }

    if (ir.registers <= 0) {
        int maxReg = paramWords - 1;
        for (const auto& ins : ir.insns) {
            for (int r : ins.regs) maxReg = std::max(maxReg, r);
            maxReg = std::max(maxReg, ins.dst);
        }
        ir.registers = maxReg + 1;
        ir.paramStart = std::max(0, ir.registers - paramWords);
        if (!isStatic) ir.thisReg = ir.paramStart;
        int idx = ir.paramStart;
        for (int i = 0; i < paramWords; ++i) ir.paramRegs[i] = idx++;
    } else if (localsCount > 0) {
        ir.registers = std::max(ir.registers, localsCount + paramWords);
        ir.paramStart = ir.registers - paramWords;
        if (!isStatic) ir.thisReg = ir.paramStart;
        int idx = ir.paramStart;
        for (int i = 0; i < paramWords; ++i) ir.paramRegs[i] = idx++;
    }

    // Resolve labels
    for (auto& ins : ir.insns) {
        const OpInfo& info = opInfo(ins.op);
        if (info.hasBranch && !ins.str.empty()) {
            auto it = ir.labels.find(ins.str);
            if (it != ir.labels.end()) ins.target = it->second;
            else diag.warn(file, ins.line, "unresolved branch label: " + ins.str);
        } else if (info.hasSwitch && !ins.str.empty()) {
            auto it = ir.dataLabels.find(ins.str);
            if (it != ir.dataLabels.end()) ins.dataIndex = it->second;
            else diag.warn(file, ins.line, "unresolved switch data: " + ins.str);
        } else if (info.hasArrayData && !ins.str.empty()) {
            auto it = ir.dataLabels.find(ins.str);
            if (it != ir.dataLabels.end()) ins.dataIndex = it->second;
            else diag.warn(file, ins.line, "unresolved array data: " + ins.str);
        }
    }
    for (auto& sw : ir.switches) {
        sw.targets.resize(sw.labels.size(), -1);
        for (size_t k = 0; k < sw.labels.size(); ++k) {
            auto it = ir.labels.find(sw.labels[k]);
            if (it != ir.labels.end()) sw.targets[k] = it->second;
            if (sw.packed) sw.keys.push_back(sw.firstKey + static_cast<int64_t>(k));
        }
    }
    for (size_t k = 0; k < rawTries.size() && k < rawTryLabels.size(); ++k) {
        const auto& labels = rawTryLabels[k];
        if (labels.size() < 3) continue;
        TryEntry te;
        te.type = rawTries[k].type;
        te.catchAll = rawTries[k].catchAll;
        auto s = ir.labels.find(labels[0]);
        auto e = ir.labels.find(labels[1]);
        auto h = ir.labels.find(labels[2]);
        if (s != ir.labels.end()) te.start = s->second;
        if (e != ir.labels.end()) te.end = e->second;
        else te.end = static_cast<int>(ir.insns.size());
        if (h != ir.labels.end()) te.handler = h->second;
        if (te.start >= 0 && te.handler >= 0 && te.end > te.start) ir.tries.push_back(te);
    }
}

}  // namespace

std::vector<std::string> tokenizeLine(const std::string& line) {
    return splitWhitespace(stripComment(line));
}

bool parseSmali(const std::string& text, const std::string& sourceName,
                ClassDecl& out, Diagnostics& diag) {
    out = ClassDecl{};
    out.fileName = sourceName;
    std::vector<std::string> lines;
    {
        std::istringstream ss(text);
        std::string l;
        while (std::getline(ss, l)) lines.push_back(l);
    }

    // Split into class-level items: directives, .field (+annotations), .method (+body), .annotation
    std::vector<Annotation> pendingAnnotations;
    std::vector<std::string> methodLines;
    bool inMethod = false;
    int methodLineNo = 0;
    MethodDecl currentMethod;
    bool pendingFieldAnnotation = false;

    for (size_t i = 0; i < lines.size(); ++i) {
        std::string stripped = trim(stripComment(lines[i]));
        if (stripped.empty()) continue;
        auto t = tokenizeLine(lines[i]);
        if (t.empty()) continue;
        const std::string& head = t[0];

        if (inMethod) {
            if (head == ".end" && t.size() >= 2 && t[1] == "method") {
                parseMethodBody(methodLines, currentMethod, diag, sourceName);
                out.methods.push_back(std::move(currentMethod));
                methodLines.clear();
                inMethod = false;
            } else {
                methodLines.push_back(lines[i]);
            }
            continue;
        }

        if (head == ".class" && t.size() >= 2) {
            for (size_t k = 1; k + 1 < t.size(); ++k) out.flags.push_back(t[k]);
            out.desc = t.back();
        } else if (head == ".super" && t.size() >= 2) {
            out.superDesc = t[1];
        } else if (head == ".implements" && t.size() >= 2) {
            out.interfaces.push_back(t[1]);
        } else if (head == ".source" && t.size() >= 2) {
            out.source = decodeSmaliString(t[1]);
        } else if (head == ".field" && t.size() >= 2) {
            FieldDecl f;
            size_t k = 1;
            for (; k < t.size(); ++k) {
                size_t colon = t[k].find(':');
                if (colon != std::string::npos && colon > 0) {
                    f.name = t[k].substr(0, colon);
                    f.desc = t[k].substr(colon + 1);
                    ++k;
                    break;
                }
                f.flags.push_back(t[k]);
            }
            for (; k < t.size(); ++k) {
                if (t[k] == "=" && k + 1 < t.size()) f.init = joinTokens(t, k + 1);
                else if (!f.init.empty()) f.init += " " + t[k];
            }
            out.fields.push_back(std::move(f));
            pendingFieldAnnotation = true;
            pendingAnnotations.clear();
        } else if (head == ".method" && t.size() >= 2) {
            currentMethod = MethodDecl{};
            size_t k = 1;
            for (; k < t.size(); ++k) {
                if (t[k].find('(') != std::string::npos) break;
                currentMethod.flags.push_back(t[k]);
            }
            if (k < t.size()) {
                size_t paren = t[k].find('(');
                currentMethod.name = t[k].substr(0, paren);
                std::string sig = (paren != std::string::npos) ? t[k].substr(paren) : t[k];
                std::vector<std::string> params;
                if (parseMethodSignature(sig, params, currentMethod.ret)) {
                    currentMethod.params = std::move(params);
                } else {
                    diag.warn(sourceName, static_cast<int>(i + 1), "bad method signature: " + sig);
                }
            }
            currentMethod.annotations = pendingAnnotations;
            pendingAnnotations.clear();
            pendingFieldAnnotation = false;
            inMethod = true;
            methodLineNo = static_cast<int>(i + 1);
            methodLines.clear();
        } else if (head == ".annotation") {
            Annotation ann;
            parseAnnotationBlock(lines, i, ann, sourceName, diag);
            --i;
            if (pendingFieldAnnotation && !out.fields.empty()) {
                out.fields.back().annotations.push_back(ann);
            } else {
                pendingAnnotations.push_back(ann);
            }
        } else if (head == ".end") {
            pendingFieldAnnotation = false;
        } else {
            pendingFieldAnnotation = false;
        }
    }
    (void)methodLineNo;
    if (out.desc.empty()) {
        diag.error(sourceName, 0, "no .class directive found");
        return false;
    }
    return true;
}

}  // namespace s2j
