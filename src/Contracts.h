#pragma once

// docs/CONTRACT.md v3 SS2, SS5, SS7 그대로 옮긴 것. 이 파일은 계약의 사본이며,
// 계약 자체가 바뀌지 않는 한(새 CONTRACT 버전) 수정하지 않는다.

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

enum class OrderStatus { Reserved, Rejected, Producing, Confirmed, Release };

struct SampleRecord {
    std::string sampleId;
    std::string name;
    double avgProductionTime;
    int yieldNumerator;
    int64_t stockQuantity;
};

struct OrderRecord {
    int64_t orderId;
    std::string sampleId;
    std::string customerName;
    int64_t orderQuantity;
    OrderStatus status;
    std::string createdAt;
};

constexpr int YIELD_DENOMINATOR = 10000;

// CONTRACT SS5.2 오류 어휘 6개 중 [D] 범주.
enum class WriteOutcome { Ok, NotFound, DuplicateKey };

// CONTRACT SS5.2 오류 어휘 6개 중 [F] 범주(예외 3종).
// 생성자는 계약에 없지만 std::runtime_error를 구성하려면 필요하다 — 의미 있는 선택의 여지가 없는 배선(wiring)이다.
class StorageUnavailable : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class StorageCorrupted : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class SchemaVersionMismatch : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// 아래 모든 메서드는 StorageUnavailable/StorageCorrupted/SchemaVersionMismatch를 던질 수 있다
// (CONTRACT SS7 주석과 동일 — 각 메서드마다 반복 표기하지 않음). 이 3개 예외 외에는 던지지 않는다.

class ISampleRepository {
public:
    virtual ~ISampleRepository() = default;

    // [R] 정상 결과. 부재는 실패가 아니다.
    virtual std::optional<SampleRecord> FindById(const std::string& sampleId) const = 0;
    virtual std::vector<SampleRecord> FindAll() const = 0;

    // [D] 도메인 거부는 WriteOutcome으로 표현한다.
    virtual WriteOutcome Add(const SampleRecord& sample) = 0;      // 키 중복 시 DuplicateKey
    virtual WriteOutcome Update(const SampleRecord& sample) = 0;   // 대상 없음 시 NotFound
    virtual WriteOutcome Delete(const std::string& sampleId) = 0; // 대상 없음 시 NotFound.
                                                                    // 참조무결성은 검증하지 않는다 — 호출 전 확인은 Model 책임.
};

// IOrderRepository에는 의도적으로 Delete/Remove 메서드가 없다(ADR-C3).
// IOrderRepository에는 의도적으로 NextOrderId 메서드가 없다(ADR-E4) — 채번은 Model 책임.
class IOrderRepository {
public:
    virtual ~IOrderRepository() = default;

    // [R] 정상 결과. 부재는 실패가 아니다.
    virtual std::optional<OrderRecord> FindById(int64_t orderId) const = 0;
    virtual std::vector<OrderRecord> FindAll() const = 0;
    virtual std::vector<OrderRecord> FindByStatus(OrderStatus status) const = 0;
    virtual std::vector<OrderRecord> FindBySampleId(const std::string& sampleId) const = 0;

    // [D] 도메인 거부는 WriteOutcome으로 표현한다.
    virtual WriteOutcome Add(const OrderRecord& order) = 0;     // 키 중복 시 DuplicateKey
    virtual WriteOutcome Update(const OrderRecord& order) = 0;  // 대상 없음 시 NotFound.
                                                                 // 상태 전이 적법성은 검증하지 않는다 — Model 책임.
};
