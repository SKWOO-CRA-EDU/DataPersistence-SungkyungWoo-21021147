#include "JsonDocumentStore.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

#include "MiniJson.h"
#include "OrderStatusCodec.h"

namespace {

constexpr int kSupportedSchemaVersion = 1;

std::string FormatDouble(double value) {
    // setprecision(17)은 double 왕복(round-trip)을 보장하는 최소 유효자릿수다.
    std::ostringstream ss;
    ss << std::setprecision(17) << value;
    return ss.str();
}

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

void JsonDocumentStore::SaveToDisk() const {
    namespace fs = std::filesystem;

    std::ostringstream out;
    out << "{\"schemaVersion\":" << schemaVersion_ << ",\"samples\":[";
    for (size_t i = 0; i < samples_.size(); ++i) {
        if (i > 0) out << ",";
        const SampleRecord& s = samples_[i];
        out << "{\"sampleId\":" << minijson::EscapeString(s.sampleId)
            << ",\"name\":" << minijson::EscapeString(s.name)
            << ",\"avgProductionTime\":" << FormatDouble(s.avgProductionTime)
            << ",\"yieldNumerator\":" << s.yieldNumerator
            << ",\"stockQuantity\":" << s.stockQuantity
            << "}";
    }
    out << "],\"orders\":[";
    for (size_t i = 0; i < orders_.size(); ++i) {
        if (i > 0) out << ",";
        const OrderRecord& o = orders_[i];
        out << "{\"orderId\":" << o.orderId
            << ",\"sampleId\":" << minijson::EscapeString(o.sampleId)
            << ",\"customerName\":" << minijson::EscapeString(o.customerName)
            << ",\"orderQuantity\":" << o.orderQuantity
            << ",\"status\":" << minijson::EscapeString(ToWireString(o.status))
            << ",\"createdAt\":" << minijson::EscapeString(o.createdAt)
            << "}";
    }
    out << "]}";
    const std::string content = out.str();

    const std::string tempPath = filePath_ + ".tmp";
    try {
        {
            std::ofstream file(tempPath, std::ios::binary | std::ios::trunc);
            if (!file) throw StorageUnavailable("cannot open temp file for write: " + tempPath);
            file << content;
            file.flush();
            if (!file) throw StorageUnavailable("failed writing temp file: " + tempPath);
        }
        // 원자적 교체: 임시 파일 작성이 끝난 뒤에만 실제 파일명을 교체한다(DESIGN.md SS4).
        std::error_code ec;
        fs::rename(tempPath, filePath_, ec);
        if (ec) throw StorageUnavailable("atomic replace failed: " + ec.message());
    } catch (const StorageUnavailable&) {
        throw;
    } catch (const std::exception& e) {
        throw StorageUnavailable(std::string("failed to save data file: ") + e.what());
    }
}

std::optional<SampleRecord> JsonDocumentStore::FindSampleById(const std::string& sampleId) const {
    for (const auto& s : samples_) {
        if (s.sampleId == sampleId) return s;
    }
    return std::nullopt;
}

std::vector<SampleRecord> JsonDocumentStore::FindAllSamples() const { return samples_; }

WriteOutcome JsonDocumentStore::AddSample(const SampleRecord& sample) {
    for (const auto& s : samples_) {
        if (s.sampleId == sample.sampleId) return WriteOutcome::DuplicateKey;
    }
    samples_.push_back(sample);
    try {
        SaveToDisk();
    } catch (...) {
        samples_.pop_back();  // 쓰기 실패 시 인메모리 상태를 디스크와 일치시켜 롤백한다.
        throw;
    }
    return WriteOutcome::Ok;
}

WriteOutcome JsonDocumentStore::UpdateSample(const SampleRecord& sample) {
    auto it = std::find_if(samples_.begin(), samples_.end(),
                            [&](const SampleRecord& s) { return s.sampleId == sample.sampleId; });
    if (it == samples_.end()) return WriteOutcome::NotFound;
    SampleRecord previous = *it;
    *it = sample;
    try {
        SaveToDisk();
    } catch (...) {
        *it = previous;
        throw;
    }
    return WriteOutcome::Ok;
}

WriteOutcome JsonDocumentStore::DeleteSample(const std::string& sampleId) {
    auto it = std::find_if(samples_.begin(), samples_.end(),
                            [&](const SampleRecord& s) { return s.sampleId == sampleId; });
    if (it == samples_.end()) return WriteOutcome::NotFound;  // 파일 쓰기 없이 즉시 반환(DESIGN.md 자기감사 #9).
    size_t index = static_cast<size_t>(it - samples_.begin());
    SampleRecord removed = *it;
    samples_.erase(it);
    try {
        SaveToDisk();
    } catch (...) {
        samples_.insert(samples_.begin() + static_cast<std::ptrdiff_t>(index), removed);
        throw;
    }
    return WriteOutcome::Ok;
}

std::optional<OrderRecord> JsonDocumentStore::FindOrderById(int64_t orderId) const {
    for (const auto& o : orders_) {
        if (o.orderId == orderId) return o;
    }
    return std::nullopt;
}

std::vector<OrderRecord> JsonDocumentStore::FindAllOrders() const { return orders_; }

std::vector<OrderRecord> JsonDocumentStore::FindOrdersByStatus(OrderStatus status) const {
    std::vector<OrderRecord> result;
    for (const auto& o : orders_) {
        if (o.status == status) result.push_back(o);
    }
    return result;
}

std::vector<OrderRecord> JsonDocumentStore::FindOrdersBySampleId(const std::string& sampleId) const {
    std::vector<OrderRecord> result;
    for (const auto& o : orders_) {
        if (o.sampleId == sampleId) result.push_back(o);
    }
    return result;
}

WriteOutcome JsonDocumentStore::AddOrder(const OrderRecord& order) {
    for (const auto& o : orders_) {
        if (o.orderId == order.orderId) return WriteOutcome::DuplicateKey;
    }
    orders_.push_back(order);
    try {
        SaveToDisk();
    } catch (...) {
        orders_.pop_back();
        throw;
    }
    return WriteOutcome::Ok;
}

WriteOutcome JsonDocumentStore::UpdateOrder(const OrderRecord& order) {
    auto it = std::find_if(orders_.begin(), orders_.end(),
                            [&](const OrderRecord& o) { return o.orderId == order.orderId; });
    if (it == orders_.end()) return WriteOutcome::NotFound;
    OrderRecord previous = *it;
    *it = order;
    try {
        SaveToDisk();
    } catch (...) {
        *it = previous;
        throw;
    }
    return WriteOutcome::Ok;
}
