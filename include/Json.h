#ifndef DTE_JSON_H
#define DTE_JSON_H

// Minimal JSON reader for tool output (e.g. dt-validate --json-output), so
// the core library needs no JSON dependency.

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace DTE::json {

class Value {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isString() const { return type_ == Type::String; }
    bool isArray() const { return type_ == Type::Array; }
    bool isObject() const { return type_ == Type::Object; }

    bool boolean() const { return bool_; }
    double number() const { return number_; }
    // The string value, or "" for other types
    const std::string& string() const { return string_; }
    // Elements of an array (empty for other types)
    const std::vector<Value>& items() const { return items_; }
    // Member of an object; a null value if missing or not an object
    const Value& operator[](const std::string& key) const;
    bool has(const std::string& key) const { return members_.count(key) > 0; }

private:
    friend class Parser;
    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0;
    std::string string_;
    std::vector<Value> items_;
    std::map<std::string, Value> members_;
};

// Parses a complete JSON document. Returns false and sets `error` on
// malformed input.
bool parse(const std::string& text, Value& out, std::string* error = nullptr);

} // namespace DTE::json

#endif // DTE_JSON_H
