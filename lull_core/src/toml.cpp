#include "lull/toml.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace lull::toml {

namespace {

std::string trim(std::string_view sv) {
    size_t start = 0;
    while (start < sv.size() && std::isspace(static_cast<unsigned char>(sv[start]))) ++start;
    size_t end = sv.size();
    while (end > start && std::isspace(static_cast<unsigned char>(sv[end - 1]))) --end;
    return std::string(sv.substr(start, end - start));
}

std::string stripComment(const std::string &line) {
    bool inDouble = false;
    bool inSingle = false;
    bool escape = false;
    for (size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (escape) {
            escape = false;
            continue;
        }
        if (inDouble && c == '\\') {
            escape = true;
            continue;
        }
        if (c == '"' && !inSingle) inDouble = !inDouble;
        else if (c == '\'' && !inDouble) inSingle = !inSingle;
        else if (c == '#' && !inDouble && !inSingle) return line.substr(0, i);
    }
    return line;
}

std::string unescapeString(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (size_t i = 0; i < sv.size(); ++i) {
        if (sv[i] == '\\' && i + 1 < sv.size()) {
            ++i;
            switch (sv[i]) {
                case 'n': out.push_back('\n'); break;
                case 't': out.push_back('\t'); break;
                case 'r': out.push_back('\r'); break;
                case '\\': out.push_back('\\'); break;
                case '"': out.push_back('"'); break;
                default: out.push_back(sv[i]); break;
            }
        } else {
            out.push_back(sv[i]);
        }
    }
    return out;
}

Value parseValue(std::string_view raw) {
    std::string s = trim(raw);
    if (s.empty()) return {};

    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') {
        return Value{unescapeString(std::string_view(s).substr(1, s.size() - 2))};
    }
    if (s.size() >= 2 && s.front() == '\'' && s.back() == '\'') {
        return Value{s.substr(1, s.size() - 2)};
    }
    if (s == "true") return Value{true};
    if (s == "false") return Value{false};

    if (s.size() >= 2 && s.front() == '[' && s.back() == ']') {
        Array arr;
        std::string inner = trim(std::string_view(s).substr(1, s.size() - 2));
        if (!inner.empty()) {
            bool inDouble = false;
            bool inSingle = false;
            bool escape = false;
            int depth = 0;
            size_t tokStart = 0;
            for (size_t i = 0; i <= inner.size(); ++i) {
                char c = (i < inner.size()) ? inner[i] : ',';
                if (escape) {
                    escape = false;
                    continue;
                }
                if (inDouble && c == '\\') {
                    escape = true;
                    continue;
                }
                if (c == '"' && !inSingle) inDouble = !inDouble;
                else if (c == '\'' && !inDouble) inSingle = !inSingle;
                else if (!inDouble && !inSingle) {
                    if (c == '[') ++depth;
                    else if (c == ']') --depth;
                    else if (c == ',' && depth == 0) {
                        std::string elem = trim(std::string_view(inner).substr(tokStart, i - tokStart));
                        if (!elem.empty()) arr.push_back(parseValue(elem));
                        tokStart = i + 1;
                    }
                }
            }
        }
        return Value{std::move(arr)};
    }

    // Remove TOML numeric underscores before parsing int/float
    std::string num;
    num.reserve(s.size());
    for (char c : s) {
        if (c != '_') num.push_back(c);
    }

    const bool looksFloat = num.find('.') != std::string::npos ||
                            num.find('e') != std::string::npos ||
                            num.find('E') != std::string::npos;
    char *endPtr = nullptr;
    if (!looksFloat) {
        long long iv = std::strtoll(num.c_str(), &endPtr, 10);
        if (endPtr && *endPtr == '\0') return Value{static_cast<int64_t>(iv)};
    }
    double dv = std::strtod(num.c_str(), &endPtr);
    if (endPtr && *endPtr == '\0') return Value{dv};

    return Value{s};
}

} // namespace

bool Value::asBool(bool def) const {
    if (auto *b = std::get_if<bool>(&data)) return *b;
    return def;
}

int64_t Value::asInt(int64_t def) const {
    if (auto *i = std::get_if<int64_t>(&data)) return *i;
    if (auto *d = std::get_if<double>(&data)) return static_cast<int64_t>(*d);
    return def;
}

double Value::asDouble(double def) const {
    if (auto *d = std::get_if<double>(&data)) return *d;
    if (auto *i = std::get_if<int64_t>(&data)) return static_cast<double>(*i);
    return def;
}

std::string Value::asString(const std::string &def) const {
    if (auto *s = std::get_if<std::string>(&data)) return *s;
    return def;
}

const Value *findKey(const Table &table, const std::string &key) {
    auto it = table.find(key);
    return (it != table.end()) ? &it->second : nullptr;
}

ParseResult parseString(const std::string &text) {
    ParseResult res;
    Table *current = &res.root;

    std::istringstream iss(text);
    std::string rawLine;
    int lineNum = 0;

    while (std::getline(iss, rawLine)) {
        ++lineNum;
        std::string line = trim(stripComment(rawLine));
        if (line.empty()) continue;

        if (line.size() >= 4 && line.starts_with("[[") && line.ends_with("]]")) {
            std::string name = trim(std::string_view(line).substr(2, line.size() - 4));
            if (name.empty()) {
                res.ok = false;
                res.error = "Empty array-of-tables header at line " + std::to_string(lineNum);
                return res;
            }
            Value &entry = res.root[name];
            if (!entry.isArray()) entry.data = Array{};
            auto &arr = std::get<Array>(entry.data);
            arr.push_back(Value{Table{}});
            current = &std::get<Table>(arr.back().data);
            continue;
        }

        if (line.size() >= 2 && line.front() == '[' && line.back() == ']') {
            std::string name = trim(std::string_view(line).substr(1, line.size() - 2));
            if (name.empty()) {
                res.ok = false;
                res.error = "Empty table header at line " + std::to_string(lineNum);
                return res;
            }
            Value &entry = res.root[name];
            if (!entry.isTable()) entry.data = Table{};
            current = &std::get<Table>(entry.data);
            continue;
        }

        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trim(std::string_view(line).substr(0, eq));
        std::string valStr = trim(std::string_view(line).substr(eq + 1));
        if (key.size() >= 2 && ((key.front() == '"' && key.back() == '"') ||
                                (key.front() == '\'' && key.back() == '\''))) {
            key = key.substr(1, key.size() - 2);
        }
        if (!key.empty()) {
            (*current)[key] = parseValue(valStr);
        }
    }

    return res;
}

ParseResult parseFile(const std::string &path) {
    std::ifstream f(path);
    if (!f.is_open()) {
        ParseResult res;
        res.ok = false;
        res.error = "Failed to open TOML file: " + path;
        return res;
    }
    std::ostringstream ss;
    ss << f.rdbuf();
    return parseString(ss.str());
}

} // namespace lull::toml
