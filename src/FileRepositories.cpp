#include "FileRepositories.h"

#include "JsonDocumentStore.h"

namespace {

class FileSampleRepository : public ISampleRepository {
public:
    explicit FileSampleRepository(std::shared_ptr<JsonDocumentStore> store) : store_(std::move(store)) {}

    std::optional<SampleRecord> FindById(const std::string& sampleId) const override {
        return store_->FindSampleById(sampleId);
    }

    std::vector<SampleRecord> FindAll() const override { return store_->FindAllSamples(); }

    WriteOutcome Add(const SampleRecord& sample) override { return store_->AddSample(sample); }

    WriteOutcome Update(const SampleRecord& sample) override { return store_->UpdateSample(sample); }

    WriteOutcome Delete(const std::string& sampleId) override { return store_->DeleteSample(sampleId); }

private:
    std::shared_ptr<JsonDocumentStore> store_;
};

class FileOrderRepository : public IOrderRepository {
public:
    explicit FileOrderRepository(std::shared_ptr<JsonDocumentStore> store) : store_(std::move(store)) {}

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
    std::shared_ptr<JsonDocumentStore> store_;
};

}  // namespace

FileRepositoryPair CreateFileRepositories(const std::string& filePath) {
    auto store = std::make_shared<JsonDocumentStore>(filePath);
    FileRepositoryPair pair;
    pair.samples = std::make_shared<FileSampleRepository>(store);
    pair.orders = std::make_shared<FileOrderRepository>(store);
    return pair;
}
