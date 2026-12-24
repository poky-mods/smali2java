#include "s2j/types.hpp"

#include <algorithm>
#include <queue>

namespace s2j {

static const std::string OBJECT_DESC = "Ljava/lang/Object;";

void ClassHierarchy::add(const ClassDecl& cls) {
    if (cls.desc.empty()) return;
    if (!cls.superDesc.empty()) supers_[cls.desc] = cls.superDesc;
    for (const auto& i : cls.interfaces) interfaces_[cls.desc].push_back(i);
}

bool ClassHierarchy::isSubtype(const std::string& subDesc, const std::string& superDesc) const {
    if (subDesc == superDesc) return true;
    if (superDesc == OBJECT_DESC) return !subDesc.empty() && (subDesc[0] == 'L' || subDesc[0] == '[');
    if (subDesc.empty() || subDesc[0] == '[') {
        if (superDesc == "Ljava/lang/Cloneable;" || superDesc == "Ljava/io/Serializable;") return true;
        if (subDesc.size() >= 2 && subDesc[0] == '[' && superDesc.size() >= 2 && superDesc[0] == '[') {
            return isSubtype(subDesc.substr(1), superDesc.substr(1));
        }
        return false;
    }
    std::queue<std::string> q;
    std::set<std::string> seen;
    q.push(subDesc);
    seen.insert(subDesc);
    while (!q.empty()) {
        std::string cur = q.front();
        q.pop();
        auto it = supers_.find(cur);
        if (it != supers_.end()) {
            if (it->second == superDesc) return true;
            if (seen.insert(it->second).second) q.push(it->second);
        }
        auto it2 = interfaces_.find(cur);
        if (it2 != interfaces_.end()) {
            for (const auto& iface : it2->second) {
                if (iface == superDesc) return true;
                if (seen.insert(iface).second) q.push(iface);
            }
        }
    }
    return false;
}

std::string ClassHierarchy::commonSuper(const std::string& a, const std::string& b) const {
    if (a.empty()) return b;
    if (b.empty()) return OBJECT_DESC;
    if (a == b) return a;
    if (isSubtype(a, b)) return b;
    if (isSubtype(b, a)) return a;
    std::set<std::string> seen;
    std::string cur = a;
    for (int depth = 0; depth < 64 && !cur.empty() && seen.insert(cur).second; ++depth) {
        if (isSubtype(b, cur)) return cur;
        auto it = supers_.find(cur);
        cur = (it != supers_.end()) ? it->second : "";
    }
    return OBJECT_DESC;
}

std::string TypeVal::descriptor() const {
    switch (kind) {
        case TyKind::Int: return "I";
        case TyKind::Boolean: return "Z";
        case TyKind::Byte: return "B";
        case TyKind::Short: return "S";
        case TyKind::Char: return "C";
        case TyKind::Long: return "J";
        case TyKind::Float: return "F";
        case TyKind::Double: return "D";
        case TyKind::Ref: return desc.empty() ? OBJECT_DESC : desc;
        case TyKind::Null: case TyKind::Unknown: default: return OBJECT_DESC;
    }
}

TypeVal typeFromDescriptor(const std::string& desc) {
    TypeVal t;
    if (desc.size() == 1) {
        switch (desc[0]) {
            case 'Z': t.kind = TyKind::Boolean; break;
            case 'B': t.kind = TyKind::Byte; break;
            case 'C': t.kind = TyKind::Char; break;
            case 'S': t.kind = TyKind::Short; break;
            case 'I': t.kind = TyKind::Int; break;
            case 'J': t.kind = TyKind::Long; break;
            case 'F': t.kind = TyKind::Float; break;
            case 'D': t.kind = TyKind::Double; break;
            default: t.kind = TyKind::Unknown; break;
        }
    } else if (desc.size() >= 2 && (desc[0] == 'L' || desc[0] == '[')) {
        t.kind = TyKind::Ref;
        t.desc = desc;
    } else {
        t.kind = TyKind::Unknown;
    }
    return t;
}

TypeVal mergeType(const TypeVal& a, const TypeVal& b, const ClassHierarchy* hier) {
    if (a.kind == TyKind::Unknown) return b;
    if (b.kind == TyKind::Unknown) return a;
    if (a.kind == b.kind && a.desc == b.desc) return a;
    if (a.kind == TyKind::Null) return b;
    if (b.kind == TyKind::Null) return a;
    if (a.isIntegral() && b.isIntegral()) {
        if (a.kind == TyKind::Int || b.kind == TyKind::Int) return {TyKind::Int, ""};
        return {TyKind::Int, ""};
    }
    if (a.kind == TyKind::Ref && b.kind == TyKind::Ref) {
        TypeVal r;
        r.kind = TyKind::Ref;
        if (hier) r.desc = hier->commonSuper(a.desc, b.desc);
        else r.desc = OBJECT_DESC;
        return r;
    }
    if (a.isReference() && b.isReference()) {
        TypeVal r;
        r.kind = TyKind::Ref;
        r.desc = a.kind == TyKind::Ref ? a.desc : b.desc;
        return r;
    }
    // Incompatible primitive families (should not occur in verified DEX): prefer a
    return a;
}

TypeVal unifyType(const TypeVal& a, const TypeVal& b, const ClassHierarchy* hier) {
    return mergeType(a, b, hier);
}

}  // namespace s2j
