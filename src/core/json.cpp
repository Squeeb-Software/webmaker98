// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
#include "json.h"

#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>

#include <glib.h>

namespace wm {

struct Json::Node {
    Type t = Type::Null;
    bool b = false;
    long long i = 0;
    double d = 0;
    std::string s;
    std::vector<Json> a;
    Items o;
};

static const std::string kEmpty;

Json::Json() = default;
Json::Json(std::nullptr_t) {}
Json::Json(bool v) : n_(std::make_shared<Node>()) { n_->t = Type::Bool; n_->b = v; }
Json::Json(int v) : n_(std::make_shared<Node>()) { n_->t = Type::Int; n_->i = v; }
Json::Json(long v) : n_(std::make_shared<Node>()) { n_->t = Type::Int; n_->i = v; }
Json::Json(long long v) : n_(std::make_shared<Node>()) { n_->t = Type::Int; n_->i = v; }
Json::Json(double v) : n_(std::make_shared<Node>()) { n_->t = Type::Double; n_->d = v; }
Json::Json(const char* s) : n_(std::make_shared<Node>()) { n_->t = Type::String; n_->s = s ? s : ""; }
Json::Json(const std::string& s) : n_(std::make_shared<Node>()) { n_->t = Type::String; n_->s = s; }
Json::Json(std::string&& s) : n_(std::make_shared<Node>()) { n_->t = Type::String; n_->s = std::move(s); }

Json Json::array() {
    auto n = std::make_shared<Node>();
    n->t = Type::Array;
    return Json(n);
}
Json Json::array(std::initializer_list<Json> items) {
    Json j = array();
    for (auto& v : items) j.n_->a.push_back(v);
    return j;
}
Json Json::object() {
    auto n = std::make_shared<Node>();
    n->t = Type::Object;
    return Json(n);
}
Json Json::object(std::initializer_list<std::pair<std::string, Json>> items) {
    Json j = object();
    for (auto& kv : items) j.set(kv.first, kv.second);
    return j;
}

Json::Type Json::type() const { return n_ ? n_->t : Type::Null; }
Json::Node& Json::node() {
    if (!n_) n_ = std::make_shared<Node>();
    return *n_;
}

bool Json::truthy() const {
    if (!n_) return false;
    switch (n_->t) {
        case Type::Null: return false;
        case Type::Bool: return n_->b;
        case Type::Int: return n_->i != 0;
        case Type::Double: return n_->d != 0;
        case Type::String: return !n_->s.empty();
        case Type::Array: return !n_->a.empty();
        case Type::Object: return !n_->o.empty();
    }
    return false;
}

long long Json::asInt(long long def) const {
    if (!n_) return def;
    switch (n_->t) {
        case Type::Bool: return n_->b ? 1 : 0;
        case Type::Int: return n_->i;
        case Type::Double:
            if (std::isnan(n_->d) || std::isinf(n_->d)) return def;
            return (long long)n_->d;
        case Type::String: {
            std::string t = n_->s;
            size_t a = t.find_first_not_of(" \t\n\r"), b = t.find_last_not_of(" \t\n\r");
            if (a == std::string::npos) return def;
            t = t.substr(a, b - a + 1);
            long long v = 0;
            auto r = std::from_chars(t.data() + (t[0] == '+' ? 1 : 0), t.data() + t.size(), v);
            if (r.ec == std::errc() && r.ptr == t.data() + t.size()) return v;
            return def;
        }
        default: return def;
    }
}

double Json::asDouble(double def) const {
    if (!n_) return def;
    switch (n_->t) {
        case Type::Bool: return n_->b ? 1 : 0;
        case Type::Int: return (double)n_->i;
        case Type::Double: return n_->d;
        case Type::String: {
            char* end = nullptr;
            const char* c = n_->s.c_str();
            double v = g_ascii_strtod(c, &end);
            if (end == c) return def;
            return v;
        }
        default: return def;
    }
}

const std::string& Json::asString() const {
    if (n_ && n_->t == Type::String) return n_->s;
    return kEmpty;
}

std::string Json::toStr() const {
    switch (type()) {
        case Type::Null: return "None";
        case Type::Bool: return n_->b ? "True" : "False";
        case Type::Int: return std::to_string(n_->i);
        case Type::Double: return pyReprFloat(n_->d);
        case Type::String: return n_->s;
        default: return pyRepr(*this);
    }
}

// ---------------------------------------------------------------- objects
bool Json::has(const std::string& k) const {
    if (!n_ || n_->t != Type::Object) return false;
    for (auto& kv : n_->o)
        if (kv.first == k) return true;
    return false;
}

Json Json::get(const std::string& k) const {
    if (!n_ || n_->t != Type::Object) return Json();
    for (auto& kv : n_->o)
        if (kv.first == k) return kv.second;
    return Json();
}

Json Json::get(const std::string& k, const Json& def) const {
    if (!n_ || n_->t != Type::Object) return def;
    for (auto& kv : n_->o)
        if (kv.first == k) return kv.second;
    return def;
}

void Json::set(const std::string& k, const Json& v) {
    Node& n = node();
    if (n.t != Type::Object) {
        n.t = Type::Object;
        n.o.clear();
    }
    for (auto& kv : n.o)
        if (kv.first == k) {
            kv.second = v;
            return;
        }
    n.o.emplace_back(k, v);
}

bool Json::erase(const std::string& k) {
    if (!n_ || n_->t != Type::Object) return false;
    for (auto it = n_->o.begin(); it != n_->o.end(); ++it)
        if (it->first == k) {
            n_->o.erase(it);
            return true;
        }
    return false;
}

Json Json::setdefault(const std::string& k, const Json& v) {
    if (has(k)) return get(k);
    set(k, v);
    return v;
}

Json::Items& Json::items() {
    Node& n = node();
    if (n.t != Type::Object) {
        static Items dummy;
        dummy.clear();
        return dummy;
    }
    return n.o;
}
const Json::Items& Json::items() const {
    static const Items empty;
    if (!n_ || n_->t != Type::Object) return empty;
    return n_->o;
}

std::string Json::str(const std::string& k, const std::string& def) const {
    Json v = get(k);
    if (v.isString()) return v.asString().empty() ? def : v.asString();
    if (!v.truthy()) return def;
    return v.toStr();
}

long long Json::i(const std::string& k, long long def) const {
    Json v = get(k);
    if (v.isNull()) return def;
    return v.asInt(def);
}

double Json::d(const std::string& k, double def) const {
    Json v = get(k);
    if (v.isNull()) return def;
    return v.asDouble(def);
}

bool Json::b(const std::string& k, bool def) const {
    if (!has(k)) return def;
    return get(k).truthy();
}

// ---------------------------------------------------------------- arrays
size_t Json::size() const {
    if (!n_) return 0;
    if (n_->t == Type::Array) return n_->a.size();
    if (n_->t == Type::Object) return n_->o.size();
    if (n_->t == Type::String) return n_->s.size();
    return 0;
}

Json Json::at(size_t i) const {
    if (!n_ || n_->t != Type::Array || i >= n_->a.size()) return Json();
    return n_->a[i];
}

void Json::push(const Json& v) {
    Node& n = node();
    if (n.t != Type::Array) {
        n.t = Type::Array;
        n.a.clear();
    }
    n.a.push_back(v);
}

void Json::insert(size_t i, const Json& v) {
    Node& n = node();
    if (n.t != Type::Array) {
        n.t = Type::Array;
        n.a.clear();
    }
    if (i > n.a.size()) i = n.a.size();
    n.a.insert(n.a.begin() + (long)i, v);
}

void Json::eraseAt(size_t i) {
    if (!n_ || n_->t != Type::Array || i >= n_->a.size()) return;
    n_->a.erase(n_->a.begin() + (long)i);
}

void Json::clear() {
    if (!n_) return;
    n_->a.clear();
    n_->o.clear();
}

std::vector<Json>& Json::arr() {
    Node& n = node();
    if (n.t != Type::Array) {
        static std::vector<Json> dummy;
        dummy.clear();
        return dummy;
    }
    return n.a;
}
const std::vector<Json>& Json::arr() const {
    static const std::vector<Json> empty;
    if (!n_ || n_->t != Type::Array) return empty;
    return n_->a;
}

long Json::indexOf(const Json& v) const {
    if (!n_ || n_->t != Type::Array) return -1;
    for (size_t i = 0; i < n_->a.size(); i++)
        if (n_->a[i].same(v)) return (long)i;
    return -1;
}

bool Json::operator==(const Json& o) const {
    Type a = type(), b = o.type();
    if (isNumber() && o.isNumber()) {
        if ((a == Type::Int || a == Type::Bool) && (b == Type::Int || b == Type::Bool)) return asInt() == o.asInt();
        return asDouble() == o.asDouble();
    }
    if (a != b) return false;
    switch (a) {
        case Type::Null: return true;
        case Type::String: return n_->s == o.n_->s;
        case Type::Array:
            if (n_->a.size() != o.n_->a.size()) return false;
            for (size_t i = 0; i < n_->a.size(); i++)
                if (n_->a[i] != o.n_->a[i]) return false;
            return true;
        case Type::Object:
            if (n_->o.size() != o.n_->o.size()) return false;
            for (auto& kv : n_->o) {
                if (!o.has(kv.first)) return false;
                if (kv.second != o.get(kv.first)) return false;
            }
            return true;
        default: return false;
    }
}

Json Json::deepcopy() const {
    if (!n_) return Json();
    auto n = std::make_shared<Node>();
    n->t = n_->t;
    n->b = n_->b;
    n->i = n_->i;
    n->d = n_->d;
    n->s = n_->s;
    for (auto& v : n_->a) n->a.push_back(v.deepcopy());
    for (auto& kv : n_->o) n->o.emplace_back(kv.first, kv.second.deepcopy());
    return Json(n);
}

Json Json::shallow() const {
    if (!n_) return Json();
    auto n = std::make_shared<Node>(*n_);
    return Json(n);
}

// ---------------------------------------------------------------- Python repr
std::string pyReprFloat(double v) {
    if (std::isnan(v)) return "nan";
    if (std::isinf(v)) return v > 0 ? "inf" : "-inf";
    if (v == 0) return std::signbit(v) ? "-0.0" : "0.0";
    // shortest round-trip digits, then lay them out the way CPython's float_repr does
    char buf[64];
    auto r = std::to_chars(buf, buf + sizeof buf, v, std::chars_format::scientific);
    std::string sci(buf, r.ptr);
    bool neg = sci[0] == '-';
    if (neg) sci = sci.substr(1);
    size_t e = sci.find('e');
    std::string mant = sci.substr(0, e);
    int exp10 = std::stoi(sci.substr(e + 1));
    std::string digits;
    for (char c : mant)
        if (c != '.') digits += c;
    while (digits.size() > 1 && digits.back() == '0') digits.pop_back();
    int decpt = exp10 + 1;  // position of the decimal point within digits
    std::string out;
    if (decpt > -4 && decpt <= 16) {
        if (decpt <= 0) {
            out = "0." + std::string(-decpt, '0') + digits;
        } else if ((size_t)decpt >= digits.size()) {
            out = digits + std::string(decpt - digits.size(), '0') + ".0";
        } else {
            out = digits.substr(0, decpt) + "." + digits.substr(decpt);
        }
    } else {
        out = digits.substr(0, 1);
        if (digits.size() > 1) out += "." + digits.substr(1);
        int x = decpt - 1;
        char eb[16];
        snprintf(eb, sizeof eb, "e%c%02d", x < 0 ? '-' : '+', x < 0 ? -x : x);
        out += eb;
    }
    return neg ? "-" + out : out;
}

static bool pyPrintable(gunichar c) {
    if (c == ' ') return true;
    if (c < 0x20 || c == 0x7f) return false;
    switch (g_unichar_type(c)) {
        case G_UNICODE_CONTROL:
        case G_UNICODE_FORMAT:
        case G_UNICODE_SURROGATE:
        case G_UNICODE_PRIVATE_USE:
        case G_UNICODE_UNASSIGNED:
        case G_UNICODE_LINE_SEPARATOR:
        case G_UNICODE_PARAGRAPH_SEPARATOR:
        case G_UNICODE_SPACE_SEPARATOR:
            return false;
        default:
            return true;
    }
}

std::string pyReprStr(const std::string& s) {
    bool hasSingle = s.find('\'') != std::string::npos, hasDouble = s.find('"') != std::string::npos;
    char q = (hasSingle && !hasDouble) ? '"' : '\'';
    std::string out(1, q);
    const char* p = s.c_str();
    const char* end = p + s.size();
    while (p < end) {
        gunichar c = g_utf8_get_char_validated(p, end - p);
        if (c == (gunichar)-1 || c == (gunichar)-2) {  // bad byte: Python would have \udcXX; keep it readable
            char b[8];
            snprintf(b, sizeof b, "\\x%02x", (unsigned char)*p);
            out += b;
            p++;
            continue;
        }
        const char* next = g_utf8_next_char(p);
        if (c == (gunichar)q || c == '\\') {
            out += '\\';
            out += (char)c;
        } else if (c == '\t') {
            out += "\\t";
        } else if (c == '\n') {
            out += "\\n";
        } else if (c == '\r') {
            out += "\\r";
        } else if (c < 0x80 && pyPrintable(c)) {
            out += (char)c;
        } else if (c >= 0x80 && pyPrintable(c)) {
            out.append(p, next - p);
        } else {
            char b[16];
            if (c <= 0xff)
                snprintf(b, sizeof b, "\\x%02x", c);
            else if (c <= 0xffff)
                snprintf(b, sizeof b, "\\u%04x", c);
            else
                snprintf(b, sizeof b, "\\U%08x", c);
            out += b;
        }
        p = next;
    }
    out += q;
    return out;
}

std::string pyRepr(const Json& v) {
    switch (v.type()) {
        case Json::Type::Null: return "None";
        case Json::Type::Bool: return v.truthy() ? "True" : "False";
        case Json::Type::Int: return std::to_string(v.asInt());
        case Json::Type::Double: return pyReprFloat(v.asDouble());
        case Json::Type::String: return pyReprStr(v.asString());
        case Json::Type::Array: {
            std::string out = "[";
            bool first = true;
            for (auto& x : v.arr()) {
                if (!first) out += ", ";
                first = false;
                out += pyRepr(x);
            }
            return out + "]";
        }
        case Json::Type::Object: {
            std::string out = "{";
            bool first = true;
            for (auto& kv : v.items()) {
                if (!first) out += ", ";
                first = false;
                out += pyReprStr(kv.first) + ": " + pyRepr(kv.second);
            }
            return out + "}";
        }
    }
    return "None";
}

// ---------------------------------------------------------------- dump
static void dumpString(std::string& out, const std::string& s) {
    out += '"';
    const char* p = s.c_str();
    const char* end = p + s.size();
    while (p < end) {
        unsigned char ch = (unsigned char)*p;
        if (ch < 0x80) {
            switch (ch) {
                case '"': out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                case '\b': out += "\\b"; break;
                case '\f': out += "\\f"; break;
                default:
                    if (ch < 0x20 || ch == 0x7f) {
                        char b[8];
                        snprintf(b, sizeof b, "\\u%04x", ch);
                        out += b;
                    } else {
                        out += (char)ch;
                    }
            }
            p++;
            continue;
        }
        gunichar c = g_utf8_get_char_validated(p, end - p);
        if (c == (gunichar)-1 || c == (gunichar)-2) {
            c = 0xfffd;
            p++;
        } else {
            p = g_utf8_next_char(p);
        }
        char b[16];
        if (c > 0xffff) {  // surrogate pair, like Python's ensure_ascii
            c -= 0x10000;
            snprintf(b, sizeof b, "\\u%04x\\u%04x", 0xd800 + (c >> 10), 0xdc00 + (c & 0x3ff));
        } else {
            snprintf(b, sizeof b, "\\u%04x", c);
        }
        out += b;
    }
    out += '"';
}

void Json::dumpTo(std::string& out, int indent, int level) const {
    switch (type()) {
        case Type::Null: out += "null"; return;
        case Type::Bool: out += n_->b ? "true" : "false"; return;
        case Type::Int: out += std::to_string(n_->i); return;
        case Type::Double:
            if (std::isnan(n_->d))
                out += "NaN";
            else if (std::isinf(n_->d))
                out += n_->d > 0 ? "Infinity" : "-Infinity";
            else
                out += pyReprFloat(n_->d);
            return;
        case Type::String: dumpString(out, n_->s); return;
        case Type::Array: {
            if (n_->a.empty()) {
                out += "[]";
                return;
            }
            out += '[';
            bool first = true;
            for (auto& v : n_->a) {
                if (!first) out += indent >= 0 ? "," : ", ";
                first = false;
                if (indent >= 0) {
                    out += '\n';
                    out.append((level + 1) * indent, ' ');
                }
                v.dumpTo(out, indent, level + 1);
            }
            if (indent >= 0) {
                out += '\n';
                out.append(level * indent, ' ');
            }
            out += ']';
            return;
        }
        case Type::Object: {
            if (n_->o.empty()) {
                out += "{}";
                return;
            }
            out += '{';
            bool first = true;
            for (auto& kv : n_->o) {
                if (!first) out += indent >= 0 ? "," : ", ";
                first = false;
                if (indent >= 0) {
                    out += '\n';
                    out.append((level + 1) * indent, ' ');
                }
                dumpString(out, kv.first);
                out += ": ";
                kv.second.dumpTo(out, indent, level + 1);
            }
            if (indent >= 0) {
                out += '\n';
                out.append(level * indent, ' ');
            }
            out += '}';
            return;
        }
    }
}

std::string Json::dump(int indent) const {
    std::string out;
    dumpTo(out, indent, 0);
    return out;
}

// ---------------------------------------------------------------- parse
namespace {
struct Parser {
    const std::string& t;
    size_t p = 0;
    explicit Parser(const std::string& text) : t(text) {}

    [[noreturn]] void fail(const std::string& what) {
        size_t line = 1, col = 1;
        for (size_t i = 0; i < p && i < t.size(); i++) {
            if (t[i] == '\n') {
                line++;
                col = 1;
            } else {
                col++;
            }
        }
        throw std::runtime_error(what + ": line " + std::to_string(line) + " column " + std::to_string(col) +
                                 " (char " + std::to_string(p) + ")");
    }
    void ws() {
        while (p < t.size() && (t[p] == ' ' || t[p] == '\t' || t[p] == '\n' || t[p] == '\r')) p++;
    }
    bool lit(const char* s) {
        size_t n = strlen(s);
        if (t.compare(p, n, s) == 0) {
            p += n;
            return true;
        }
        return false;
    }
    static void put(std::string& out, unsigned c) {
        char b[8];
        int n = g_unichar_to_utf8(c, b);
        out.append(b, n);
    }
    unsigned hex4() {
        if (p + 4 > t.size()) fail("Invalid \\uXXXX escape");
        unsigned v = 0;
        for (int k = 0; k < 4; k++) {
            char c = t[p + k];
            v <<= 4;
            if (c >= '0' && c <= '9')
                v |= c - '0';
            else if (c >= 'a' && c <= 'f')
                v |= c - 'a' + 10;
            else if (c >= 'A' && c <= 'F')
                v |= c - 'A' + 10;
            else
                fail("Invalid \\uXXXX escape");
        }
        p += 4;
        return v;
    }
    std::string string() {
        p++;  // opening quote
        std::string out;
        while (true) {
            if (p >= t.size()) fail("Unterminated string starting at");
            char c = t[p];
            if (c == '"') {
                p++;
                return out;
            }
            if (c == '\\') {
                p++;
                if (p >= t.size()) fail("Unterminated string starting at");
                char e = t[p++];
                switch (e) {
                    case '"': out += '"'; break;
                    case '\\': out += '\\'; break;
                    case '/': out += '/'; break;
                    case 'b': out += '\b'; break;
                    case 'f': out += '\f'; break;
                    case 'n': out += '\n'; break;
                    case 'r': out += '\r'; break;
                    case 't': out += '\t'; break;
                    case 'u': {
                        unsigned u = hex4();
                        if (u >= 0xd800 && u <= 0xdbff && p + 6 <= t.size() && t[p] == '\\' && t[p + 1] == 'u') {
                            size_t save = p;
                            p += 2;
                            unsigned lo = hex4();
                            if (lo >= 0xdc00 && lo <= 0xdfff) {
                                put(out, 0x10000 + ((u - 0xd800) << 10) + (lo - 0xdc00));
                                break;
                            }
                            p = save;
                        }
                        if (u >= 0xd800 && u <= 0xdfff) u = 0xfffd;  // lone surrogate
                        put(out, u);
                        break;
                    }
                    default: p--; fail("Invalid \\escape");
                }
                continue;
            }
            if ((unsigned char)c < 0x20) fail("Invalid control character at");
            out += c;
            p++;
        }
    }
    Json number() {
        size_t s = p;
        if (t[p] == '-') p++;
        if (lit("Infinity")) return Json(-INFINITY);
        bool isFloat = false;
        while (p < t.size() && isdigit((unsigned char)t[p])) p++;
        if (p < t.size() && t[p] == '.') {
            isFloat = true;
            p++;
            while (p < t.size() && isdigit((unsigned char)t[p])) p++;
        }
        if (p < t.size() && (t[p] == 'e' || t[p] == 'E')) {
            isFloat = true;
            p++;
            if (p < t.size() && (t[p] == '+' || t[p] == '-')) p++;
            while (p < t.size() && isdigit((unsigned char)t[p])) p++;
        }
        std::string num = t.substr(s, p - s);
        if (num == "-" || num.empty()) {
            p = s;
            fail("Expecting value");
        }
        if (!isFloat) {
            long long v = 0;
            auto r = std::from_chars(num.data(), num.data() + num.size(), v);
            if (r.ec == std::errc()) return Json(v);
        }
        return Json(g_ascii_strtod(num.c_str(), nullptr));
    }
    Json value(int depth) {
        if (depth > 500) fail("Too deeply nested");
        ws();
        if (p >= t.size()) fail("Expecting value");
        char c = t[p];
        if (c == '{') {
            p++;
            Json obj = Json::object();
            ws();
            if (p < t.size() && t[p] == '}') {
                p++;
                return obj;
            }
            while (true) {
                ws();
                if (p >= t.size() || t[p] != '"') fail("Expecting property name enclosed in double quotes");
                std::string k = string();
                ws();
                if (p >= t.size() || t[p] != ':') fail("Expecting ':' delimiter");
                p++;
                obj.set(k, value(depth + 1));
                ws();
                if (p < t.size() && t[p] == ',') {
                    p++;
                    continue;
                }
                if (p < t.size() && t[p] == '}') {
                    p++;
                    return obj;
                }
                fail("Expecting ',' delimiter");
            }
        }
        if (c == '[') {
            p++;
            Json arr = Json::array();
            ws();
            if (p < t.size() && t[p] == ']') {
                p++;
                return arr;
            }
            while (true) {
                arr.push(value(depth + 1));
                ws();
                if (p < t.size() && t[p] == ',') {
                    p++;
                    continue;
                }
                if (p < t.size() && t[p] == ']') {
                    p++;
                    return arr;
                }
                fail("Expecting ',' delimiter");
            }
        }
        if (c == '"') return Json(string());
        if (lit("true")) return Json(true);
        if (lit("false")) return Json(false);
        if (lit("null")) return Json();
        if (lit("NaN")) return Json(NAN);
        if (lit("Infinity")) return Json(INFINITY);
        if (c == '-' || isdigit((unsigned char)c)) return number();
        fail("Expecting value");
    }
};
}  // namespace

Json Json::parse(const std::string& text) {
    Parser ps(text);
    if (text.size() >= 3 && (unsigned char)text[0] == 0xef && (unsigned char)text[1] == 0xbb &&
        (unsigned char)text[2] == 0xbf)
        ps.p = 3;
    Json v = ps.value(0);
    ps.ws();
    if (ps.p != text.size()) ps.fail("Extra data");
    return v;
}

}  // namespace wm
