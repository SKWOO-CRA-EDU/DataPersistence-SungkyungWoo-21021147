#include "InMemoryRepositories.h"

#include <algorithm>
#include <vector>

#include "OrderStatusCodec.h"

namespace {

// JsonDocumentStore와 대칭되는 인메모리 버전 — 파일 I/O가 없으므로 schemaVersion 개념도,
// StorageUnavailable/StorageCorrupted/SchemaVersionMismatch를 던질 이유도 없다.
class InMemoryDocumentStore {
public:
    std::optional<SampleRecord> FindSampleById(const std::string& sampleId) const {
        for (const auto& s : samples_) {
            if (s.sampleId == sampleId) return s;
        }
        return std::nullopt;
    }

    std::vector<SampleRecord> FindAllSamples() const { return samples_; }

    WriteOutcome AddSample(const SampleRecord& sample) {
        for (const auto& s : samples_) {
            if (s.sampleId == sample.sampleId) return WriteOutcome::DuplicateKey;
        }
        samples_.push_back(sample);
        return WriteOutcome::Ok;
    }

    WriteOutcome UpdateSample(const SampleRecord& sample) {
        auto it = std::find_if(samples_.begin(), samples_.end(),
                                [&](const SampleRecord& s) { return s.sampleId == sample.sampleId; });
        if (it == samples_.end()) return WriteOutcome::NotFound;
        *it = sample;
        return WriteOutcome::Ok;
    }

    WriteOutcome DeleteSample(const std::string& sampleId) {
        auto it = std::find_if(samples_.begin(), samples_.end(),
                                [&](const SampleRecord& s) { return s.sampleId == sampleId; });
        if (it == samples_.end()) return WriteOutcome::NotFound;
        samples_.erase(it);
        return WriteOutcome::Ok;
    }

    std::optional<OrderRecord> FindOrderById(int64_t orderId) const {
        for (const auto& o : orders_) {
            if (o.orderId == orderId) return o;
        }
        return std::nullopt;
    }

    std::vector<OrderRecord> FindAllOrders() const { return orders_; }

    std::vector<OrderRecord> FindOrdersByStatus(OrderStatus status) const {
        std::vector<OrderRecord> result;
        for (const auto& o : orders_) {
            if (o.status == status) result.push_back(o);
        }
        return result;
    }

    std::vector<OrderRecord> FindOrdersBySampleId(const std::string& sampleId) const {
        std::vector<OrderRecord> result;
        for (const auto& o : orders_) {
            if (o.sampleId == sampleId) result.push_back(o);
        }
        return result;
    }

    WriteOutcome AddOrder(const OrderRecord& order) {
        for (const auto& o : orders_) {
            if (o.orderId == order.orderId) return WriteOutcome::DuplicateKey;
        }
        orders_.push_back(order);
        return WriteOutcome::Ok;
    }

    WriteOutcome UpdateOrder(const OrderRecord& order) {
        auto it = std::find_if(orders_.begin(), orders_.end(),
                                [&](const OrderRecord& o) { return o.orderId == order.orderId; });
        if (it == orders_.end()) return WriteOutcome::NotFound;
        *it = order;
        return WriteOutcome::Ok;
    }

private:
    std::vector<SampleRecord> samples_;
    std::vector<OrderRecord> orders_;
};

class InMemorySampleRepository : public ISampleRepository {
public:
    explicit InMemorySampleRepository(std::shared_ptr<InMemoryDocumentStore> store) : store_(std::move(store)) {}

    std::optional<SampleRecord> FindById(const std::string& sampleId) const override {
        return store_->FindSampleById(sampleId);
    }

    std::vector<SampleRecord> FindAll() const override { return store_->FindAllSamples(); }

    WriteOutcome Add(const SampleRecord& sample) override { return store_->AddSample(sample); }

    WriteOutcome Update(const SampleRecord& sample) override { return store_->UpdateSample(sample); }

    WriteOutcome Delete(const std::string& sampleId) override { return store_->DeleteSample(sampleId); }

private:
    std::shared_ptr<InMemoryDocumentStore> store_;
};

class InMemoryOrderRepository : public IOrderRepository {
public:
    explicit InMemoryOrderRepository(std::shared_ptr<InMemoryDocumentStore> store) : store_(std::move(store)) {}

    std::optional<OrderRecord> FindById(int64_t orderId) const override { return store_->FindOrderById(orderId); }

    std::vector<OrderRecord> FindAll() const override { return store_->FindAllOrders(); }

    std::vector<OrderRecord> FindByStatus(OrderStatus status) const override {
        return store_->FindOrdersByStatus(status);
    }

    std::vector<OrderRecord> FindBySampleId(const std::string& sampleId) const override {
        return store_->FindOrdersBySampleId(sampleId);
    }

    WriteOutcome Add(const OrderRecord& order) override { return store_->AddOrder(order); }

    WriteOutcome Update(const OrderRecord& order) override { return store_->UpdateOrder(order); }

private:
    std::shared_ptr<InMemoryDocumentStore> store_;
};

}  // namespace

InMemoryRepositoryPair CreateInMemoryRepositories() {
    auto store = std::make_shared<InMemoryDocumentStore>();
    InMemoryRepositoryPair pair;
    pair.samples = std::make_shared<InMemorySampleRepository>(store);
    pair.orders = std::make_shared<InMemoryOrderRepository>(store);
    return pair;
}
