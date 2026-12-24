#include "s2j/descriptor.hpp"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

namespace s2j {

static bool isPrimitiveChar(char c) {
    return c == 'Z' || c == 'B' || c == 'C' || c == 'S' || c == 'I' ||
           c == 'J' || c == 'F' || c == 'D';
}

Descriptor parseDescriptor(const std::string& s) {
    Descriptor d;
    if (s.empty()) return d;
    if (s == "V") { d.kind = Descriptor::Void; d.value = "V"; return d; }
    if (s.size() == 1 && isPrimitiveChar(s[0])) {
        d.kind = Descriptor::Primitive; d.value = s; return d;
    }
    if (s[0] == '[') {
        Descriptor elem = parseDescriptor(s.substr(1));
        if (elem.valid() && elem.kind != Descriptor::Void) {
            d.kind = Descriptor::Array; d.value = elem.kind == Descriptor::Object ? elem.value : elem.value;
        }
        return d;
    }
    if (s[0] == 'L' && s.size() >= 3 && s.back() == ';') {
        d.kind = Descriptor::Object; d.value = s; return d;
    }
    return d;
}

bool isDescriptor(const std::string& s) {
    return parseDescriptor(s).valid();
}

int typeWordCount(const std::string& desc) {
    Descriptor d = parseDescriptor(desc);
    return d.valid() ? d.words() : 1;
}

std::string descriptorFromInternalName(const std::string& internal) {
    if (internal.empty()) return internal;
    if (internal[0] == 'L' && internal.back() == ';') return internal;
    if (internal[0] == '[' || (internal.size() == 1 && isPrimitiveChar(internal[0]))) return internal;
    return "L" + internal + ";";
}

std::string internalNameFromDescriptor(const std::string& desc) {
    if (desc.size() >= 3 && desc[0] == 'L' && desc.back() == ';') {
        return desc.substr(1, desc.size() - 2);
    }
    return desc;
}

bool parseFieldRef(const std::string& s, FieldRef& out) {
    out = FieldRef{};
    size_t arrow = s.find("->");
    if (arrow == std::string::npos) return false;
    std::string owner = s.substr(0, arrow);
    std::string rest = s.substr(arrow + 2);
    size_t colon = rest.rfind(':');
    if (colon == std::string::npos) return false;
    out.owner = owner;
    out.name = rest.substr(0, colon);
    out.type = rest.substr(colon + 1);
    if (!isDescriptor(out.type)) return false;
    out.valid = true;
    return true;
}

bool parseMethodProto(const std::string& s, std::vector<std::string>& params, std::string& ret) {
    params.clear();
    if (s.empty() || s[0] != '(') return false;
    size_t close = s.find(')');
    if (close == std::string::npos) return false;
    std::string p = s.substr(1, close - 1);
    ret = s.substr(close + 1);
    if (!isDescriptor(ret)) return false;
    size_t i = 0;
    while (i < p.size()) {
        size_t start = i;
        if (p[i] == '[') {
            while (i < p.size() && p[i] == '[') ++i;
        }
        if (i >= p.size()) return false;
        if (p[i] == 'L') {
            size_t end = p.find(';', i);
            if (end == std::string::npos) return false;
            i = end + 1;
        } else if (isPrimitiveChar(p[i])) {
            ++i;
        } else {
            return false;
        }
        params.push_back(p.substr(start, i - start));
    }
    return true;
}

bool parseMethodRef(const std::string& s, MethodRef& out) {
    out = MethodRef{};
    size_t arrow = s.find("->");
    if (arrow == std::string::npos) return false;
    out.owner = s.substr(0, arrow);
    std::string rest = s.substr(arrow + 2);
    size_t paren = rest.find('(');
    if (paren == std::string::npos) return false;
    out.name = rest.substr(0, paren);
    if (!parseMethodProto(rest.substr(paren), out.params, out.ret)) return false;
    out.valid = true;
    return true;
}

bool parseMethodSignature(const std::string& s, std::vector<std::string>& params, std::string& ret) {
    return parseMethodProto(s, params, ret);
}

std::string decodeSmaliString(const std::string& raw) {
    size_t begin = 0, end = raw.size();
    if (raw.size() >= 2 && raw.front() == '"' && raw.back() == '"') {
        begin = 1;
        end = raw.size() - 1;
    }
    std::string out;
    out.reserve(end - begin);
    for (size_t i = begin; i < end; ++i) {
        char c = raw[i];
        if (c != '\\' || i + 1 >= end) { out.push_back(c); continue; }
        char n = raw[++i];
        switch (n) {
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case '\\': out.push_back('\\'); break;
            case '"': out.push_back('"'); break;
            case '\'': out.push_back('\''); break;
            case '/': out.push_back('/'); break;
            case 'u': {
                if (i + 4 < end) {
                    unsigned int cp = 0;
                    if (sscanf(raw.c_str() + i + 1, "%4x", &cp) == 1) {
                        // Encode UTF-8
                        if (cp < 0x80) out.push_back(static_cast<char>(cp));
                        else if (cp < 0x800) {
                            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
                            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                        } else {
                            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
                            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                        }
                        i += 4;
                    }
                }
                break;
            }
            default:
                if (n >= '0' && n <= '7') {
                    int val = n - '0';
                    int cnt = 1;
                    while (cnt < 3 && i + 1 < end && raw[i + 1] >= '0' && raw[i + 1] <= '7') {
                        val = val * 8 + (raw[++i] - '0');
                        ++cnt;
                    }
                    out.push_back(static_cast<char>(val));
                } else {
                    out.push_back(n);
                }
                break;
        }
    }
    return out;
}

std::string escapeJavaString(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 2);
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\\': out += "\\\\"; break;
            case '"': out += "\\\""; break;
            default:
                if (c < 0x20 || c == 0x7f) {
                    char buf[8];
                    snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    out.push_back('"');
    return out;
}

bool parseNumericLiteral(const std::string& s, NumericLiteral& out) {
    out = NumericLiteral{};
    if (s.empty()) return false;
    std::string t = s;
    // strip trailing type suffix
    char last = t.back();
    if (last == 'L' || last == 'l') { out.isLong = true; t.pop_back(); }
    else if (last == 'F' || last == 'f') { out.isFloat = true; t.pop_back(); }
    else if (last == 'D' || last == 'd') { out.isDouble = true; t.pop_back(); }
    else if (last == 'S' || last == 's' || last == 't' || last == 'T') { t.pop_back(); }
    if (t.empty()) return false;

    bool hex = false;
    size_t p = 0;
    if (t[p] == '-' || t[p] == '+') ++p;
    if (p + 1 < t.size() && t[p] == '0' && (t[p + 1] == 'x' || t[p + 1] == 'X')) {
        hex = true;
        p += 2;
    }
    bool fp = !hex && (t.find('.') != std::string::npos || t.find('e') != std::string::npos ||
                       t.find('E') != std::string::npos);
    if (fp || out.isFloat || out.isDouble) {
        char* endp = nullptr;
        double v = strtod(t.c_str(), &endp);
        if (endp == t.c_str()) return false;
        out.fp = v;
        out.isDouble = true;
        memcpy(&out.bits, &v, sizeof(v));
        return true;
    }
    errno = 0;
    char* endp = nullptr;
    long long v = strtoll(t.c_str(), &endp, hex ? 16 : 10);
    if (endp == t.c_str() || errno == ERANGE) return false;
    out.bits = static_cast<int64_t>(v);
    out.fp = static_cast<double>(v);
    return true;
}

std::vector<std::string> splitTopLevel(const std::string& s, char delim) {
    std::vector<std::string> parts;
    int paren = 0, brace = 0, angle = 0;
    bool inStr = false;
    size_t start = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (inStr) {
            if (c == '\\' && i + 1 < s.size()) { ++i; continue; }
            if (c == '"') inStr = false;
            continue;
        }
        if (c == '"') { inStr = true; continue; }
        if (c == '(') ++paren;
        else if (c == ')') --paren;
        else if (c == '{') ++brace;
        else if (c == '}') --brace;
        else if (c == '<') ++angle;
        else if (c == '>') --angle;
        else if (c == delim && paren == 0 && brace == 0 && angle == 0) {
            parts.push_back(s.substr(start, i - start));
            start = i + 1;
        }
    }
    if (start < s.size()) parts.push_back(s.substr(start));
    return parts;
}

}  // namespace s2j
