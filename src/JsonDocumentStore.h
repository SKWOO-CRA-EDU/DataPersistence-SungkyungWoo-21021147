#pragma once

// 계약에 없는 내부 컴포넌트(DESIGN.md SS2.1). RootDocument(CONTRACT.md SS3) 전체의
// load/save를 이 클래스 하나가 소유해, FileSampleRepository/FileOrderRepository가
// schemaVersion을 중복 관리하지 않고 원자적 교체를 한 번에 공유하도록 한다.
//
// 라이브러리 예외 재포장 경계(ADR-E2, DESIGN.md SS2.2)이기도 하다: 이 클래스의 공개
// 메서드 밖으로는 StorageUnavailable/StorageCorrupted/SchemaVersionMismatch 세 가지만 나간다.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Contracts.h"

class JsonDocumentStore {
public:
    explicit JsonDocumentStore(std::string filePath);

    std::optional<SampleRecord> FindSampleById(const std::string& sampleId) const;
    std::vector<SampleRecord> FindAllSamples() const;
    WriteOutcome AddSample(const SampleRecord& sample);
    WriteOutcome UpdateSample(const SampleRecord& sample);
    WriteOutcome DeleteSample(const std::string& sampleId);

    std::optional<OrderRecord> FindOrderById(int64_t orderId) const;
    std::vector<OrderRecord> FindAllOrders() const;
    std::vector<OrderRecord> FindOrdersByStatus(OrderStatus status) const;
    std::vector<OrderRecord> FindOrdersBySampleId(const std::string& sampleId) const;
    WriteOutcome AddOrder(const OrderRecord& order);
    WriteOutcome UpdateOrder(const OrderRecord& order);

private:
    void LoadFromDisk();  // 파일이 없으면 빈 문서로 초기화하고 쓰지 않는다(lazy write).
    void SaveToDisk() const;  // temp 파일 + 원자적 교체.

    std::string filePath_;
    int schemaVersion_ = 1;
    std::vector<SampleRecord> samples_;
    std::vector<OrderRecord> orders_;
};
