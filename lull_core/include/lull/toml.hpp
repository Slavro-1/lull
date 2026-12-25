#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <variant>
#include <vector>

namespace lull::toml {

struct Value;
using Table = std::map<std::string, Value>;
using Array = std::vector<Value>;

struct Value {
    using Storage = std::variant<std::monostate, bool, int64_t, double, std::string, Array, Table>;
    Storage data;

    bool isNull() const { return std::holds_alternative<std::monostate>(data); }
    bool isBool() const { return std::holds_alternative<bool>(data); }
    bool isInt() const { return std::holds_alternative<int64_t>(data); }
    bool isDouble() const { return std::holds_alternative<double>(data); }
    bool isString() const { return std::holds_alternative<std::string>(data); }
    bool isArray() const { return std::holds_alternative<Array>(data); }
    bool isTable() const { return std::holds_alternative<Table>(data); }

    bool asBool(bool def = false) const;
    int64_t asInt(int64_t def = 0) const;
    double asDouble(double def = 0.0) const;
    float asFloat(float def = 0.0f) const { return static_cast<float>(asDouble(def)); }
    std::string asString(const std::string &def = {}) const;
    const Array *asArray() const { return std::get_if<Array>(&data); }
    const Table *asTable() const { return std::get_if<Table>(&data); }
};

struct ParseResult {
    Table root;
    bool ok = true;
    std::string error;
};

ParseResult parseString(const std::string &text);
ParseResult parseFile(const std::string &path);

const Value *findKey(const Table &table, const std::string &key);

} // namespace lull::toml
