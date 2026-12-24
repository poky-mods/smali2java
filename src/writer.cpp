#include "s2j/writer.hpp"

#include <algorithm>
#include <cstdio>
#include <map>
#include <set>
#include <sstream>

#include "s2j/descriptor.hpp"
#include "s2j/stmt.hpp"

namespace s2j {

namespace {

std::string packageOf(const std::string& desc) {
    if (desc.size() < 2 || desc[0] != 'L') return "";
    size_t slash = desc.rfind('/');
    if (slash == std::string::npos) return "";
    std::string p = desc.substr(1, slash - 1);
    for (char& c : p) if (c == '/') c = '.';
    return p;
}

std::string simpleOf(const std::string& desc) {
    if (desc.size() < 2 || desc[0] != 'L') return desc;
    size_t slash = desc.rfind('/');
    return (slash == std::string::npos) ? desc.substr(1, desc.size() - 2)
                                        : desc.substr(slash + 1, desc.size() - slash - 2);
}

std::string javaModifier(const std::string& f) {
    if (f == "public" || f == "private" || f == "protected" || f == "static" ||
        f == "final" || f == "abstract" || f == "synchronized" || f == "native" ||
        f == "strictfp" || f == "volatile" || f == "transient") return f;
    return "";
}

std::string modifiersString(const std::vector<std::string>& flags) {
    static const char* order[] = {"public", "protected", "private", "abstract", "static",
                                  "final", "synchronized", "native", "strictfp", "volatile", "transient"};
    std::string out;
    for (const char* m : order) {
        if (hasFlag(flags, m)) {
            if (!out.empty()) out += " ";
            out += m;
        }
    }
    if (hasFlag(flags, "declared-synchronized")) {
        if (!out.empty()) out += " ";
        out += "synchronized";
    }
    return out;
}

std::string fieldInit(const std::string& desc, const std::string& raw) {
    if (raw.empty()) return "";
    std::string s = raw;
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.erase(s.begin());
    if (s.empty()) return "";
    if (s[0] == '"') return escapeJavaString(decodeSmaliString(s));
    if (desc == "Z" || desc == "B" || desc == "C" || desc == "S" || desc == "I" ||
        desc == "J" || desc == "F" || desc == "D") {
        NumericLiteral lit;
        if (parseNumericLiteral(s, lit)) {
            if (desc == "Z") return lit.bits != 0 ? "true" : "false";
            if (desc == "J") return std::to_string(lit.bits) + "L";
            if (desc == "F") {
                float f = 0.0f;
                uint32_t u = static_cast<uint32_t>(lit.bits);
                __builtin_memcpy(&f, &u, sizeof(f));
                char buf[64];
                snprintf(buf, sizeof(buf), "%.9gf", static_cast<double>(f));
                return buf;
            }
            if (desc == "D") {
                double d = 0.0;
                uint64_t u = static_cast<uint64_t>(lit.bits);
                __builtin_memcpy(&d, &u, sizeof(d));
                char buf[64];
                snprintf(buf, sizeof(buf), "%.17g", d);
                return buf;
            }
            return std::to_string(static_cast<int32_t>(lit.bits));
        }
    }
    if (desc.size() > 1 && (desc[0] == 'L' || desc[0] == '[')) {
        if (s == "null") return "null";
    }
    return s;
}

}  // namespace

void JavaWriter::collectExprTypes(const ExprPtr& e) {
    if (!e) return;
    if (!e->desc.empty()) allTypes_.insert(e->desc);
    if (!e->elemDesc.empty()) allTypes_.insert(e->elemDesc);
    if (!e->owner.empty()) allTypes_.insert(e->owner);
    collectExprTypes(e->obj);
    collectExprTypes(e->lhs);
    collectExprTypes(e->rhs);
    collectExprTypes(e->cond);
    for (const auto& a : e->args) collectExprTypes(a);
    for (const auto& d : e->dims) collectExprTypes(d);
}

void JavaWriter::collectStmtTypes(const StmtPtr& s) {
    if (!s) return;
    if (!s->desc.empty()) allTypes_.insert(s->desc);
    collectExprTypes(s->expr);
    collectExprTypes(s->rhs);
    for (const auto& c : s->body) collectStmtTypes(c);
    for (const auto& c : s->elseBody) collectStmtTypes(c);
    for (const auto& c : s->finallyBody) collectStmtTypes(c);
    for (const auto& c : s->cases) for (const auto& x : c.body) collectStmtTypes(x);
    for (const auto& c : s->catches) {
        allTypes_.insert(c.type);
        for (const auto& x : c.body) collectStmtTypes(x);
    }
}

void JavaWriter::collectAnnotation(const Annotation& a) {
    allTypes_.insert(a.type);
    for (const auto& kv : a.values) {
        if (kv.second.kind == AnnotationValue::Type) allTypes_.insert(kv.second.text);
        if (kv.second.kind == AnnotationValue::SubAnnotation) {
            Annotation sub;
            sub.type = kv.second.text;
            sub.values = kv.second.fields;
            collectAnnotation(sub);
        }
    }
}

void JavaWriter::collectTypes(const ClassDecl& cls) {
    allTypes_.clear();
    imports_.clear();
    simpleToDesc_.clear();
    qualifiedTypes_.clear();
    allTypes_.insert(cls.desc);
    if (!cls.superDesc.empty()) allTypes_.insert(cls.superDesc);
    for (const auto& i : cls.interfaces) allTypes_.insert(i);
    for (const auto& f : cls.fields) {
        allTypes_.insert(f.desc);
        for (const auto& a : f.annotations) collectAnnotation(a);
    }
    for (const auto& m : cls.methods) {
        allTypes_.insert(m.ret);
        for (const auto& p : m.params) allTypes_.insert(p);
        for (const auto& a : m.annotations) collectAnnotation(a);
        for (const auto& s : m.body) collectStmtTypes(s);
    }
    for (const auto& a : cls.annotations) collectAnnotation(a);
}

void JavaWriter::buildImports(const std::string& pkg) {
    std::map<std::string, std::set<std::string>> simpleCandidates;
    std::set<std::string> objectTypes;
    for (const auto& d : allTypes_) {
        std::string base = d;
        while (!base.empty() && base[0] == '[') base = base.substr(1);
        if (base.empty() || base[0] != 'L') continue;
        objectTypes.insert(base);
        std::string p = packageOf(base);
        std::string s = simpleOf(base);
        if (p == "java.lang" || p == pkg || p.empty()) continue;
        simpleCandidates[s].insert(base);
    }
    for (const auto& d : objectTypes) {
        std::string p = packageOf(d);
        std::string s = simpleOf(d);
        if (p == "java.lang" || p == pkg || p.empty()) {
            qualifiedTypes_[d] = s;
        } else if (simpleCandidates[s].size() == 1) {
            imports_.insert(d);
            qualifiedTypes_[d] = s;
        } else {
            qualifiedTypes_[d] = p + "." + s;
        }
    }
}

std::string JavaWriter::qualify(const std::string& desc) const {
    if (desc.empty()) return "Object";
    if (desc.size() == 1) {
        switch (desc[0]) {
            case 'V': return "void";
            case 'Z': return "boolean";
            case 'B': return "byte";
            case 'C': return "char";
            case 'S': return "short";
            case 'I': return "int";
            case 'J': return "long";
            case 'F': return "float";
            case 'D': return "double";
            default: return "Object";
        }
    }
    auto it = qualifiedTypes_.find(desc);
    if (it != qualifiedTypes_.end()) return it->second;
    std::string base = desc;
    int dims = 0;
    while (!base.empty() && base[0] == '[') { base = base.substr(1); ++dims; }
    std::string name;
    if (base.size() >= 2 && base[0] == 'L') {
        auto bit = qualifiedTypes_.find(base);
        name = (bit != qualifiedTypes_.end()) ? bit->second : (packageOf(base) + "." + simpleOf(base));
    } else {
        name = qualify(base);
    }
    for (int i = 0; i < dims; ++i) name += "[]";
    return name;
}

std::string JavaWriter::type(const std::string& desc) const {
    return qualify(desc);
}

std::string JavaWriter::className(const std::string& desc) const {
    std::string base = desc;
    while (!base.empty() && base[0] == '[') base = base.substr(1);
    return qualify(base);
}

static std::string annotationComment(const Annotation& a, const TypeFormatter& fmt) {
    std::string s = "// @" + fmt.type(a.type);
    if (!a.values.empty()) {
        s += "(";
        for (size_t i = 0; i < a.values.size(); ++i) {
            if (i) s += ", ";
            if (!a.values[i].first.empty()) s += a.values[i].first + " = ";
            s += a.values[i].second.text;
        }
        s += ")";
    }
    return s;
}

std::string JavaWriter::write(const ClassDecl& cls) {
    collectTypes(cls);
    std::string pkg = packageOf(cls.desc);
    std::string simple = simpleOf(cls.desc);
    buildImports(pkg);

    std::ostringstream out;
    out << "// Decompiled from " << cls.fileName;
    if (!cls.source.empty()) out << " (source: " << cls.source << ")";
    out << "\n";
    if (!pkg.empty()) out << "package " << pkg << ";\n\n";
    for (const auto& d : imports_) {
        out << "import " << packageOf(d) << "." << simpleOf(d) << ";\n";
    }
    if (!imports_.empty()) out << "\n";
    for (const auto& a : cls.annotations) out << annotationComment(a, *this) << "\n";

    std::string mods = modifiersString(cls.flags);
    bool isIface = hasFlag(cls.flags, "interface");
    bool isEnum = hasFlag(cls.flags, "enum");
    std::string kind = isIface ? "interface" : (isEnum ? "enum" : "class");
    if (mods.empty()) mods = "public";
    out << mods << " " << kind << " " << simple;
    if (!cls.superDesc.empty() && !isIface && cls.superDesc != "Ljava/lang/Object;") {
        out << " extends " << type(cls.superDesc);
    }
    if (!cls.interfaces.empty()) {
        out << (isIface ? " extends " : " implements ");
        for (size_t i = 0; i < cls.interfaces.size(); ++i) {
            if (i) out << ", ";
            out << type(cls.interfaces[i]);
        }
    }
    out << " {\n";

    for (const auto& f : cls.fields) {
        for (const auto& a : f.annotations) out << "    " << annotationComment(a, *this) << "\n";
        out << "    " << modifiersString(f.flags) << " " << type(f.desc) << " " << f.name;
        if (!f.init.empty()) out << " = " << fieldInit(f.desc, f.init);
        out << ";\n";
    }
    if (!cls.fields.empty() && !cls.methods.empty()) out << "\n";

    for (const auto& m : cls.methods) {
        for (const auto& a : m.annotations) out << "    " << annotationComment(a, *this) << "\n";
        bool isCtor = (m.name == "<init>");
        bool isClinit = (m.name == "<clinit>");
        std::string mmods = modifiersString(m.flags);
        if (isClinit) {
            out << "    static {\n";
        } else {
            if (mmods.empty() && !isIface) mmods = "public";
            out << "    " << mmods << " ";
            if (isCtor) out << simple;
            else out << type(m.ret) << " " << m.name;
            out << "(";
            for (size_t i = 0; i < m.params.size(); ++i) {
                if (i) out << ", ";
                out << type(m.params[i]) << " p" << i;
            }
            out << ")";
        }
        if (hasFlag(m.flags, "abstract") || hasFlag(m.flags, "native")) {
            out << ";\n";
        } else if (m.hasBody || m.decompiled) {
            out << " {\n";
            std::string bodyText;
            writeStmts(m.body, *this, bodyText, 2);
            out << bodyText;
            out << "    }\n";
        } else {
            out << " {\n        // method body unavailable\n    }\n";
        }
        out << "\n";
    }
    out << "}\n";
    return out.str();
}

}  // namespace s2j
