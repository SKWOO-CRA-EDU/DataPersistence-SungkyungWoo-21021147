#include "MiniJson.h"

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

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

namespace {

class Reader {
public:
    explicit Reader(const std::string& text) : text_(text) {}

    Value ParseDocument() {
        SkipWs();
        Value v = ParseValue();
        SkipWs();
        if (pos_ != text_.size()) throw ParseError("trailing characters after JSON value");
        return v;
    }

private:
    const std::string& text_;
    size_t pos_ = 0;

    char Peek() const {
        if (pos_ >= text_.size()) throw ParseError("unexpected end of input");
        return text_[pos_];
    }

    char Next() {
        char c = Peek();
        ++pos_;
        return c;
    }

    void Expect(char c) {
        if (Next() != c) throw ParseError(std::string("expected '") + c + "'");
    }

    void SkipWs() {
        while (pos_ < text_.size()) {
            char c = text_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    Value ParseValue() {
        SkipWs();
        char c = Peek();
        if (c == '{') return ParseObject();
        if (c == '[') return ParseArray();
        if (c == '"') return Value::MakeString(ParseStringLiteral());
        if (c == '-' || (c >= '0' && c <= '9')) return ParseNumber();
        throw ParseError("unexpected character");
    }

    Value ParseObject() {
        Expect('{');
        Value obj = Value::MakeObject();
        SkipWs();
        if (Peek() == '}') {
            ++pos_;
            return obj;
        }
        while (true) {
            SkipWs();
            std::string key = ParseStringLiteral();
            SkipWs();
            Expect(':');
            Value value = ParseValue();
            obj.Set(key, std::move(value));
            SkipWs();
            char c = Next();
            if (c == ',') continue;
            if (c == '}') break;
            throw ParseError("expected ',' or '}' in object");
        }
        return obj;
    }

    Value ParseArray() {
        Expect('[');
        Value arr = Value::MakeArray();
        SkipWs();
        if (Peek() == ']') {
            ++pos_;
            return arr;
        }
        while (true) {
            Value value = ParseValue();
            arr.Push(std::move(value));
            SkipWs();
            char c = Next();
            if (c == ',') continue;
            if (c == ']') break;
            throw ParseError("expected ',' or ']' in array");
        }
        return arr;
    }

    std::string ParseStringLiteral() {
        Expect('"');
        std::string out;
        while (true) {
            if (pos_ >= text_.size()) throw ParseError("unterminated string");
            char c = text_[pos_++];
            if (c == '"') break;
            if (c == '\\') {
                if (pos_ >= text_.size()) throw ParseError("unterminated escape");
                char esc = text_[pos_++];
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        // BMP 코드포인트만 지원(서로게이트 쌍 미지원) — 우리가 쓰는 출력에는 \u가
                        // 없으므로 이 경로는 외부에서 편집된 파일을 만났을 때만 실행된다.
                        if (pos_ + 4 > text_.size()) throw ParseError("invalid \\u escape");
                        unsigned code = 0;
                        for (int i = 0; i < 4; ++i) {
                            char h = text_[pos_++];
                            code <<= 4;
                            if (h >= '0' && h <= '9') code |= static_cast<unsigned>(h - '0');
                            else if (h >= 'a' && h <= 'f') code |= static_cast<unsigned>(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') code |= static_cast<unsigned>(h - 'A' + 10);
                            else throw ParseError("invalid hex digit in \\u escape");
                        }
                        if (code < 0x80) {
                            out.push_back(static_cast<char>(code));
                        } else if (code < 0x800) {
                            out.push_back(static_cast<char>(0xC0 | (code >> 6)));
                            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
                        } else {
                            out.push_back(static_cast<char>(0xE0 | (code >> 12)));
                            out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
                            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
                        }
                        break;
                    }
                    default:
                        throw ParseError("invalid escape sequence");
                }
            } else {
                out.push_back(c);
            }
        }
        return out;
    }

    Value ParseNumber() {
        size_t start = pos_;
        if (Peek() == '-') ++pos_;
        while (pos_ < text_.size() && std::isdigit(static_cast<unsigned char>(text_[pos_]))) ++pos_;
        if (pos_ < text_.size() && text_[pos_] == '.') {
            ++pos_;
            while (pos_ < text_.size() && std::isdigit(static_cast<unsigned char>(text_[pos_]))) ++pos_;
        }
        if (pos_ < text_.size() && (text_[pos_] == 'e' || text_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < text_.size() && (text_[pos_] == '+' || text_[pos_] == '-')) ++pos_;
            while (pos_ < text_.size() && std::isdigit(static_cast<unsigned char>(text_[pos_]))) ++pos_;
        }
        if (pos_ == start) throw ParseError("invalid number");
        return Value::MakeNumber(text_.substr(start, pos_ - start));
    }
};

}  // namespace

Value Parse(const std::string& text) { return Reader(text).ParseDocument(); }

std::string EscapeString(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 2);
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    out.push_back('"');
    return out;
}

}  // namespace minijson
