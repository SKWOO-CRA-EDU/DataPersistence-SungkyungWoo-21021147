#pragma once

// 실제 영속 구현체(DESIGN.md SS2). ISampleRepository/IOrderRepository 뒤에 두는
// 두 구현 중 하나 — 디스크에 쓰는 쪽. 둘 다 같은 JsonDocumentStore를 공유해서
// schemaVersion을 한 곳에서만 관리한다(DESIGN.md SS2.1).

#include <memory>
#include <string>

#include "Contracts.h"

struct FileRepositoryPair {
    std::shared_ptr<ISampleRepository> samples;
    std::shared_ptr<IOrderRepository> orders;
};

// filePath에 저장된 RootDocument(CONTRACT.md SS3)를 공유하는 Sample/Order 저장소 쌍을 만든다.
FileRepositoryPair CreateFileRepositories(const std::string& filePath);
