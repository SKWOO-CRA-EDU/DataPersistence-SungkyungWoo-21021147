#include "MiniJson.h"

namespace minijson {

Value Value::MakeObject() {
    Value v;
    v.type_ = Type::Object;
    return v;
}

Value Value::MakeArray() {
    Value v;
    v.type_ = Type::Array;
    return v;
}

Value Value::MakeString(std::string s) {
    Value v;
    v.type_ = Type::String;
    v.raw_ = std::move(s);
    return v;
}

Value Value::MakeNumber(std::string rawToken) {
    Value v;
    v.type_ = Type::Number;
    v.raw_ = std::move(rawToken);
    return v;
}

void Value::Set(const std::string& key, Value value) {
    object_.emplace_back(key, std::move(value));
}

const Value* Value::Find(const std::string& key) const {
    for (const auto& [k, v] : object_) {
        if (k == key) return &v;
    }
    return nullptr;
}

void Value::Push(Value value) { array_.push_back(std::move(value)); }

const std::string& Value::RequireString() const {
    if (type_ != Type::String) throw ParseError("expected string");
    return raw_;
}

int64_t Value::RequireInt64() const {
    if (type_ != Type::Number) throw ParseError("expected number");
    try {
        size_t consumed = 0;
        long long value = std::stoll(raw_, &consumed);
        if (consumed != raw_.size()) throw ParseError("trailing characters in number");
        return static_cast<int64_t>(value);
    } catch (const std::exception&) {
        throw ParseError("invalid int64 literal: " + raw_);
    }
}

int Value::RequireInt() const {
    int64_t v = RequireInt64();
    return static_cast<int>(v);
}

double Value::RequireDouble() const {
    if (type_ != Type::Number) throw ParseError("expected number");
    try {
        size_t consumed = 0;
        double value = std::stod(raw_, &consumed);
        if (consumed != raw_.size()) throw ParseError("trailing characters in number");
        return value;
    } catch (const std::exception&) {
        throw ParseError("invalid double literal: " + raw_);
    }
}

const Value& Value::RequireObject() const {
    if (type_ != Type::Object) throw ParseError("expected object");
    return *this;
}

const Value& Value::RequireArray() const {
    if (type_ != Type::Array) throw ParseError("expected array");
    return *this;
}

namespace {
const Value& RequireField(const Value& obj, const std::string& key) {
    obj.RequireObject();
    const Value* field = obj.Find(key);
    if (field == nullptr) throw ParseError("missing field: " + key);
    return *field;
}
}  // namespace

const std::string& Value::RequireStringField(const std::string& key) const {
    return RequireField(*this, key).RequireString();
}

int64_t Value::RequireInt64Field(const std::string& key) const {
    return RequireField(*this, key).RequireInt64();
}

int Value::RequireIntField(const std::string& key) const {
    return RequireField(*this, key).RequireInt();
}

double Value::RequireDoubleField(const std::string& key) const {
    return RequireField(*this, key).RequireDouble();
}

const Value& Value::RequireArrayField(const std::string& key) const {
    return RequireField(*this, key).RequireArray();
}

}  // namespace minijson
