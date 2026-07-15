#pragma once

// 테스트용 두 번째 구현체(DESIGN.md SS2) — 디스크 I/O가 없다. FileRepositories와
// 대칭 모양(공유 인메모리 문서 + 두 얇은 어댑터)을 취하지만 영속화는 하지 않는다.

#include <memory>

#include "Contracts.h"

struct InMemoryRepositoryPair {
    std::shared_ptr<ISampleRepository> samples;
    std::shared_ptr<IOrderRepository> orders;
};

// 매번 새 빈 문서로 시작하는 Sample/Order 저장소 쌍을 만든다(프로세스 종료 시 데이터는 사라진다).
InMemoryRepositoryPair CreateInMemoryRepositories();
