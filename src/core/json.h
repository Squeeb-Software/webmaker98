// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// A small JSON value with Python semantics: objects keep their key order, and containers are
// shared by reference (like Python dicts and lists), so `Json el = page.get("elements").at(0)`
// is the element itself, not a copy. Use deepcopy() for a real copy.
// dump() writes exactly what Python's json.dump(..., indent=1) writes, so project files made by
// WebMaker 98 1.x and 2.x look the same.
#pragma once

#include <cstdint>
#include <initializer_list>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace wm {

class Json {
public:
    enum class Type { Null, Bool, Int, Double, String, Array, Object };
    using Items = std::vector<std::pair<std::string, Json>>;

    Json();
    Json(std::nullptr_t);
    Json(bool v);
    Json(int v);
    Json(long v);
    Json(long long v);
    Json(double v);
    Json(const char* s);
    Json(const std::string& s);
    Json(std::string&& s);

    static Json array();
    static Json array(std::initializer_list<Json> items);
    static Json object();
    static Json object(std::initializer_list<std::pair<std::string, Json>> items);

    Type type() const;
    bool isNull() const { return type() == Type::Null; }
    bool isBool() const { return type() == Type::Bool; }
    bool isInt() const { return type() == Type::Int; }
    bool isDouble() const { return type() == Type::Double; }
    bool isNumber() const { auto t = type(); return t == Type::Int || t == Type::Double || t == Type::Bool; }
    bool isString() const { return type() == Type::String; }
    bool isArray() const { return type() == Type::Array; }
    bool isObject() const { return type() == Type::Object; }

    // Python truthiness: None, False, 0, "", [] and {} are false.
    bool truthy() const;
    // Python int(): ints, floats (towards zero), bools and number strings.
    long long asInt(long long def = 0) const;
    double asDouble(double def = 0) const;
    // The string, or "" when this isn't a string.
    const std::string& asString() const;
    // Python str() of a scalar ("True", "12", "1.5", "None").
    std::string toStr() const;

    // ---- objects
    bool has(const std::string& k) const;
    Json get(const std::string& k) const;                    // null when missing
    Json get(const std::string& k, const Json& def) const;   // def when missing
    void set(const std::string& k, const Json& v);
    bool erase(const std::string& k);
    Json setdefault(const std::string& k, const Json& v);
    Items& items();
    const Items& items() const;
    // shortcuts with Python-ish conversions
    std::string str(const std::string& k, const std::string& def = "") const;  // `x.get(k) or def` for strings
    long long i(const std::string& k, long long def = 0) const;                 // int(x.get(k, def))
    double d(const std::string& k, double def = 0) const;
    bool b(const std::string& k, bool def = false) const;                       // bool(x.get(k, def))

    // ---- arrays
    size_t size() const;
    Json at(size_t i) const;
    void push(const Json& v);
    void insert(size_t i, const Json& v);
    void eraseAt(size_t i);
    void clear();
    std::vector<Json>& arr();
    const std::vector<Json>& arr() const;
    long indexOf(const Json& v) const;   // by identity, -1 if absent

    // identity (Python `is`)
    bool same(const Json& o) const { return n_ == o.n_; }
    const void* id() const { return n_.get(); }
    // deep equality with Python semantics (1 == 1.0 == True)
    bool operator==(const Json& o) const;
    bool operator!=(const Json& o) const { return !(*this == o); }
    Json deepcopy() const;
    // shallow copy of an object or array (Python dict(x) / list(x))
    Json shallow() const;

    // indent < 0: compact like json.dumps(x) ("a": 1, ...); indent >= 0: pretty like json.dump(x, indent=n)
    std::string dump(int indent = -1) const;
    // Throws std::runtime_error with a Python-like message on bad input.
    static Json parse(const std::string& text);

private:
    struct Node;
    std::shared_ptr<Node> n_;
    explicit Json(std::shared_ptr<Node> n) : n_(std::move(n)) {}
    Node& node();
    const Node* cnode() const { return n_.get(); }
    void dumpTo(std::string& out, int indent, int level) const;
};

// Python's repr() of a float ("0.1", "1e-05", "1.0") and of a str ('a', "it's").
std::string pyReprFloat(double v);
std::string pyReprStr(const std::string& s);
// repr() of a JSON value as Python would print the loaded object.
std::string pyRepr(const Json& v);

}  // namespace wm
