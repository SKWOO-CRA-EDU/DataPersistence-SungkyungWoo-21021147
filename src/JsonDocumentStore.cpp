#include "JsonDocumentStore.h"

#include <filesystem>
#include <fstream>
#include <sstream>

#include "MiniJson.h"
#include "OrderStatusCodec.h"

namespace {

constexpr int kSupportedSchemaVersion = 1;

}  // namespace

JsonDocumentStore::JsonDocumentStore(std::string filePath) : filePath_(std::move(filePath)) {
    LoadFromDisk();
}

void JsonDocumentStore::LoadFromDisk() {
    namespace fs = std::filesystem;

    std::error_code existsEc;
    if (!fs::exists(filePath_, existsEc)) {
        // 최초 실행: 빈 문서로 초기화하고 파일은 쓰지 않는다(lazy write).
        schemaVersion_ = kSupportedSchemaVersion;
        samples_.clear();
        orders_.clear();
        return;
    }

    std::string content;
    try {
        std::ifstream in(filePath_, std::ios::binary);
        if (!in) throw StorageUnavailable("cannot open data file for read: " + filePath_);
        std::ostringstream buffer;
        buffer << in.rdbuf();
        content = buffer.str();
    } catch (const StorageUnavailable&) {
        throw;
    } catch (const std::exception& e) {
        throw StorageUnavailable(std::string("failed to read data file: ") + e.what());
    }

    minijson::Value root;
    try {
        root = minijson::Parse(content);
    } catch (const minijson::ParseError& e) {
        throw StorageCorrupted(std::string("failed to parse data file: ") + e.what());
    }

    std::vector<SampleRecord> loadedSamples;
    std::vector<OrderRecord> loadedOrders;
    int version = 0;

    try {
        version = root.RequireIntField("schemaVersion");
    } catch (const minijson::ParseError& e) {
        throw StorageCorrupted(std::string("malformed schemaVersion: ") + e.what());
    }
    if (version != kSupportedSchemaVersion) {
        throw SchemaVersionMismatch("unsupported schemaVersion: " + std::to_string(version));
    }

    try {
        const minijson::Value& samplesArray = root.RequireArrayField("samples");
        for (const auto& item : samplesArray.Items()) {
            SampleRecord record;
            record.sampleId = item.RequireStringField("sampleId");
            record.name = item.RequireStringField("name");
            record.avgProductionTime = item.RequireDoubleField("avgProductionTime");
            record.yieldNumerator = item.RequireIntField("yieldNumerator");
            record.stockQuantity = item.RequireInt64Field("stockQuantity");
            loadedSamples.push_back(std::move(record));
        }

        const minijson::Value& ordersArray = root.RequireArrayField("orders");
        for (const auto& item : ordersArray.Items()) {
            OrderRecord record;
            record.orderId = item.RequireInt64Field("orderId");
            record.sampleId = item.RequireStringField("sampleId");
            record.customerName = item.RequireStringField("customerName");
            record.orderQuantity = item.RequireInt64Field("orderQuantity");
            const std::string& statusText = item.RequireStringField("status");
            std::optional<OrderStatus> status = FromWireString(statusText);
            if (!status.has_value()) {
                // CONTRACT SS6 불변식 위반: Order.status가 SS2의 5개 열거값 밖.
                throw StorageCorrupted("invalid Order.status value: " + statusText);
            }
            record.status = *status;
            record.createdAt = item.RequireStringField("createdAt");
            loadedOrders.push_back(std::move(record));
        }
    } catch (const minijson::ParseError& e) {
        throw StorageCorrupted(std::string("malformed record in data file: ") + e.what());
    }

    // 외부 조작으로 생긴 중복 키 탐지(CONTRACT SS9 — 탐지를 보장하지는 않으나, 발견되면 StorageCorrupted).
    for (size_t i = 0; i < loadedSamples.size(); ++i) {
        for (size_t j = i + 1; j < loadedSamples.size(); ++j) {
            if (loadedSamples[i].sampleId == loadedSamples[j].sampleId) {
                throw StorageCorrupted("duplicate sampleId in storage: " + loadedSamples[i].sampleId);
            }
        }
    }
    for (size_t i = 0; i < loadedOrders.size(); ++i) {
        for (size_t j = i + 1; j < loadedOrders.size(); ++j) {
            if (loadedOrders[i].orderId == loadedOrders[j].orderId) {
                throw StorageCorrupted("duplicate orderId in storage: " + std::to_string(loadedOrders[i].orderId));
            }
        }
    }

    schemaVersion_ = version;
    samples_ = std::move(loadedSamples);
    orders_ = std::move(loadedOrders);
}
