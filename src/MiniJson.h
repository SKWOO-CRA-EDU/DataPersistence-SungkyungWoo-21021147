#pragma once

// 계약에 없는 내부 유틸리티. RootDocument(CONTRACT.md SS3) 하나만 읽고 쓰면 되므로,
// 범용 JSON 라이브러리를 도입하는 대신 이 스키마 전용의 최소 파서/직렬화기를 직접 둔다.
// 이 파일 자체는 "저장 방식은 저장소 자유"(CONTRACT SS3)에 속하는 구현 세부사항이다.

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace minijson {

// 파싱 실패를 알리는 내부 예외. 공개 API(JsonDocumentStore) 경계를 넘어가면 안 되며,
// 그 경계에서 반드시 StorageCorrupted로 재포장한다(ADR-E2, DESIGN.md SS2.2).
class ParseError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class Value {
public:
    enum class Type { Object, Array, String, Number };

    Value() : type_(Type::Object) {}

    static Value MakeObject();
    static Value MakeArray();
    static Value MakeString(std::string s);
    static Value MakeNumber(std::string rawToken);

    Type GetType() const { return type_; }

    // Object 전용
    void Set(const std::string& key, Value value);
    const Value* Find(const std::string& key) const;

    // Array 전용
    void Push(Value value);
    const std::vector<Value>& Items() const { return array_; }

    // String/Number 전용
    const std::string& AsRaw() const { return raw_; }

    // 타입 검증 후 변환. 타입이 다르거나 숫자 파싱이 실패하면 ParseError를 던진다.
    const std::string& RequireString() const;
    int64_t RequireInt64() const;
    int RequireInt() const;
    double RequireDouble() const;
    const Value& RequireObject() const;
    const Value& RequireArray() const;

    // key가 없거나 타입이 다르면 ParseError.
    const std::string& RequireStringField(const std::string& key) const;
    int64_t RequireInt64Field(const std::string& key) const;
    int RequireIntField(const std::string& key) const;
    double RequireDoubleField(const std::string& key) const;
    const Value& RequireArrayField(const std::string& key) const;

private:
    Type type_;
    std::string raw_;                                  // String/Number
    std::vector<Value> array_;                          // Array
    std::vector<std::pair<std::string, Value>> object_; // Object (삽입 순서 보존)
};

// 전체 텍스트가 정확히 하나의 JSON 값이어야 한다(트레일링 문자 허용 안 함). 실패 시 ParseError.
Value Parse(const std::string& text);

// 문자열 이스케이프(따옴표/역슬래시/제어문자)만 처리한다 — 우리가 쓴 것만 우리가 읽으므로
// 그 외 문자는 원본 UTF-8 바이트 그대로 쓴다(JSON 표준상 허용됨).
std::string EscapeString(const std::string& s);

}  // namespace minijson
