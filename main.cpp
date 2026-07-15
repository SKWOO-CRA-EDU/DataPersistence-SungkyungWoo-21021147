#include <filesystem>
#include <iostream>
#include <string>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "src/Contracts.h"
#include "src/FileRepositories.h"
#include "src/InMemoryRepositories.h"

namespace {

int g_failures = 0;

void Check(bool condition, const std::string& label) {
    if (condition) {
        std::cout << "  [OK]   " << label << "\n";
    } else {
        std::cout << "  [FAIL] " << label << "\n";
        ++g_failures;
    }
}

SampleRecord MakeSample(const std::string& id) {
    return SampleRecord{id, "Widget-" + id, 1.5, 9250, 100};
}

OrderRecord MakeOrder(int64_t id, const std::string& sampleId) {
    return OrderRecord{id, sampleId, "Acme", 10, OrderStatus::Reserved, "2026-07-15T10:30:00Z"};
}

// 명제 2("저장 방식을 교체해도 상위 계층은 바뀌지 않는다")를 보이는 상위 계층 대역.
// ISampleRepository/IOrderRepository 인터페이스만 사용하고, 어떤 구현인지는 모른다.
void ExerciseCrudRoundTrip(ISampleRepository& samples, IOrderRepository& orders, const std::string& label) {
    std::cout << label << "\n";

    Check(samples.Add(MakeSample("S1")) == WriteOutcome::Ok, "Sample Add(S1) -> Ok");
    Check(samples.Add(MakeSample("S1")) == WriteOutcome::DuplicateKey, "Sample Add(S1) 중복 -> DuplicateKey");

    auto found = samples.FindById("S1");
    Check(found.has_value() && found->name == "Widget-S1", "Sample FindById(S1) 필드 일치");
    Check(!samples.FindById("NO-SUCH").has_value(), "Sample FindById(존재하지 않음) -> nullopt");

    SampleRecord updated = MakeSample("S1");
    updated.stockQuantity = 999;
    Check(samples.Update(updated) == WriteOutcome::Ok, "Sample Update(S1) -> Ok");
    Check(samples.FindById("S1")->stockQuantity == 999, "Sample Update 반영 확인");
    Check(samples.Update(MakeSample("NO-SUCH")) == WriteOutcome::NotFound, "Sample Update(존재하지 않음) -> NotFound");

    Check(orders.Add(MakeOrder(1, "S1")) == WriteOutcome::Ok, "Order Add(1) -> Ok");
    Check(orders.Add(MakeOrder(1, "S1")) == WriteOutcome::DuplicateKey, "Order Add(1) 중복 -> DuplicateKey");
    Check(orders.FindById(1).has_value(), "Order FindById(1)");
    Check(!orders.FindById(999).has_value(), "Order FindById(존재하지 않음) -> nullopt");
    Check(orders.FindBySampleId("S1").size() == 1, "Order FindBySampleId(S1)");
    Check(orders.FindByStatus(OrderStatus::Reserved).size() == 1, "Order FindByStatus(Reserved)");
    Check(orders.FindByStatus(OrderStatus::Release).empty(), "Order FindByStatus(Release) 비어 있음");

    Check(samples.Delete("NO-SUCH") == WriteOutcome::NotFound, "Sample Delete(존재하지 않음) -> NotFound");
    Check(samples.Delete("S1") == WriteOutcome::Ok, "Sample Delete(S1) -> Ok");
    Check(!samples.FindById("S1").has_value(), "Sample Delete 이후 FindById -> nullopt");
}

void RunInMemoryDemo() {
    InMemoryRepositoryPair pair = CreateInMemoryRepositories();
    ExerciseCrudRoundTrip(*pair.samples, *pair.orders, "== InMemory 구현체 ==");
}

void RunFileRestartDemo(const std::string& dataFile) {
    std::filesystem::remove(dataFile);

    {
        FileRepositoryPair pair = CreateFileRepositories(dataFile);
        ExerciseCrudRoundTrip(*pair.samples, *pair.orders, "== File 구현체 (재시작 전) ==");
        // 재시작 전 상태: S1은 삭제됐고, Order 1만 남아 있어야 한다.
        pair.orders->Update(OrderRecord{1, "S1", "Acme", 10, OrderStatus::Confirmed, "2026-07-15T10:30:00Z"});
    }  // pair가 스코프를 벗어나며 JsonDocumentStore도 파괴된다 — 프로세스 종료를 시뮬레이션.

    {
        // 새 JsonDocumentStore로 같은 파일을 다시 연다 — 재시작 시뮬레이션(PRD FR-03).
        FileRepositoryPair pair = CreateFileRepositories(dataFile);
        auto order = pair.orders->FindById(1);
        Check(order.has_value() && order->status == OrderStatus::Confirmed,
              "재시작 후 Order(1).status == Confirmed 유지 (명제 1)");
        Check(!pair.samples->FindById("S1").has_value(), "재시작 후에도 Sample(S1) 삭제 상태 유지");

        // 최초 실행(파일 없음) 시나리오는 위 remove() 직후의 첫 CreateFileRepositories 호출이 이미 보여줬다:
        // 예외 없이 빈 상태로 시작해서 정상적으로 Add를 받아들였다.
    }

    std::filesystem::remove(dataFile);
}

}  // namespace

int main() {
    SetConsoleOutputCP(CP_UTF8);  // 소스가 /utf-8로 컴파일되므로 콘솔 출력도 UTF-8로 맞춘다.
    std::cout << "DataPersistence smoke test\n\n";

    RunInMemoryDemo();
    std::cout << "\n";
    RunFileRestartDemo("data.smoketest.json");

    std::cout << "\n";
    if (g_failures == 0) {
        std::cout << "전체 통과.\n";
        return 0;
    }
    std::cout << g_failures << "건 실패.\n";
    return 1;
}
