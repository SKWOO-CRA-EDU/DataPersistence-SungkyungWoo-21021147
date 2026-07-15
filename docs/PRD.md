# PRD — DataPersistence PoC

> 근거: 아래 명제, `docs/CONTRACT.md`. 그 외 문서·구현체는 근거로 사용하지 않는다.
> CONTRACT.md는 다른 저장소에서 확정된 계약의 사본이며 본 저장소에서 수정하지 않는다.

## 0. 증명 대상 명제

1. 프로세스를 종료했다가 재시작해도 데이터는 완전히 동일하다.
2. 저장 방식을 교체해도 상위 계층은 바뀌지 않는다.

본 PoC는 위 두 문장을 `ISampleRepository` / `IOrderRepository`(CONTRACT §5)의 구현을 통해 증명하는 것 이외의 목적을 갖지 않는다.

## 1. 배경

CONTRACT.md는 4개 저장소(ConsoleMVC, DataPersistence, DataMonitor, DummyDataGenerator)에 공통 배포된 데이터 모델·영속 포맷 계약이다. 본 저장소(DataPersistence)는 그중 "저장소(Repository) 인터페이스"(CONTRACT §5)의 실제 구현체와, 그 구현체가 명제 1·2를 만족함을 보이는 최소 증거만을 산출한다.

## 2. 범위

### 2.1 In scope

| ID | 항목 |
|---|---|
| S1 | CONTRACT §5의 `ISampleRepository`, `IOrderRepository` 인터페이스에 대한 최소 1개 구현체 (예: 파일 기반) |
| S2 | CONTRACT §3 스키마(`schemaVersion`, `samples[]`, `orders[]`, 필드명/타입)를 따르는 직렬화·역직렬화 |
| S3 | 저장(Save) → 프로세스 종료 → 재시작 → 로드(Load) 시 전체 데이터 동일성 검증 |
| S4 | 서로 다른 저장 방식(예: 파일 포맷 A vs B, 또는 파일 vs 인메모리 스텁)을 같은 인터페이스로 교체했을 때 상위 계층(호출부) 코드 변경 없이 동작함을 보이는 증거 |
| S5 | `NextOrderId()`(CONTRACT §5, ADR-Q15)의 재시작 간 연속성(자동증가 값이 재시작 후에도 이어짐) |
| S6 | 저장소 파일이 없는 최초 실행 시 빈 상태(`schemaVersion=1`, 빈 배열)로 정상 초기화 |
| S7 | 쓰기 도중 프로세스가 중단되어도 기존 저장 파일이 손상되지 않는 원자적 교체(CONTRACT §3 "원자적 교체 구현은 저장소 자유"에 따른 자유 구현) |

### 2.2 Out of scope

| ID | 항목 | 비고 |
|---|---|---|
| O1 | 콘솔/UI, 사용자 입력 처리 | ConsoleMVC 저장소 책임 |
| O2 | 주문 상태 전이 로직(CONTRACT §4 T1~T6) 자체의 비즈니스 실행 | 상위 계층 책임, 본 저장소는 값을 있는 그대로 저장/조회만 함 |
| O3 | Yield/ShortageQuantity/ActualProductionQuantity/TotalProductionTime 등 계산 로직(CONTRACT §6) | 상위 계층 책임 |
| O4 | 생산큐(ProductionQueueItem) FIFO 실행·스케줄링 | 상위 계층 책임 |
| O5 | 등록 시 유효성 검증(AvgProductionTime>0, Yield∈(0,1], OrderQuantity>0 등 거부 로직) | 상위 계층 책임, 본 저장소는 이미 유효한 레코드를 저장한다고 가정 |
| O6 | 재고 상태(Sufficient/Insufficient/Depleted) 판정·모니터링 | DataMonitor 저장소 책임 |
| O7 | 더미 데이터 생성 | DummyDataGenerator 저장소 책임 |
| O8 | 다중 프로세스 동시 접근, 파일 잠금, 레이스 컨디션 방지 | PoC 범위 밖 |
| O9 | 네트워크/원격/클라우드 저장소, DB 서버 연동 | PoC 범위 밖 |
| O10 | 스키마 버전 간 마이그레이션 로직(schemaVersion 값 자체 기록만 함) | PoC 범위 밖 |
| O11 | 성능/확장성/대용량 벤치마크 | PoC 범위 밖 |
| O12 | 암호화, 접근 제어, 보안 | PoC 범위 밖 |
| O13 | 백업, 버전 이력, 스냅샷, 실행 취소(undo) | PoC 범위 밖 |
| O14 | 로깅/모니터링/알림 인프라 | PoC 범위 밖 |
| O15 | CONTRACT.md 자체의 수정·확장 | 다른 저장소에서 확정, 본 저장소는 수정 금지 |
| O16 | GUI, 파일 포맷을 사람이 읽기 좋게 만드는 것(pretty-printing 등 부가 기능) | PoC 범위 밖 |

(비범위 16항목 > 범위 7항목 — 의도된 구성. 본 저장소는 "영속화가 동작함"만 증명하면 된다.)

## 3. 기능 요구사항 (FR)

### FR-01 — Sample 저장 후 재조회 시 필드 동일

- Given: 유효한 `SampleRecord`(CONTRACT §1.2/§5) 하나가 `ISampleRepository::Add`로 저장되어 있다.
- When: 같은 프로세스 내에서 `FindById(sampleId)`를 호출한다.
- Then: 반환된 레코드의 모든 필드(sampleId, name, avgProductionTime, yieldNumerator, stockQuantity)가 저장 시 값과 완전히 동일하다.

### FR-02 — Order 저장 후 재조회 시 필드 동일

- Given: 유효한 `OrderRecord`(CONTRACT §1.3/§5)가 `IOrderRepository::Add`로 저장되어 있다.
- When: 같은 프로세스 내에서 `FindById(orderId)`를 호출한다.
- Then: 반환된 레코드의 모든 필드(orderId, sampleId, customerName, orderQuantity, status, createdAt)가 저장 시 값과 완전히 동일하다.

### FR-03 — 재시작 후 전체 데이터 동일성 (명제 1 핵심)

- Given: 여러 건의 Sample·Order가 저장되어 있고 프로세스가 정상 종료되었다.
- When: 새 프로세스를 시작하여 동일한 저장소 구현으로 `FindAll()`을 호출한다.
- Then: 종료 직전 `FindAll()` 결과와 재시작 후 `FindAll()` 결과가 (순서 무관 집합 비교 기준으로) 완전히 동일하다. 하나도 누락·중복·변형되지 않는다.

### FR-04 — 스키마 필드/타입 준수

- Given: 저장소 구현이 데이터를 영속 매체에 기록한다.
- When: 기록된 결과를 CONTRACT §3의 `RootDocument`/`SampleRecord`/`OrderRecord` 스키마와 대조한다.
- Then: `schemaVersion`, 필드명, 타입(특히 `yieldNumerator`는 정수, `stockQuantity`/`orderQuantity`/`orderId`는 int64, `createdAt`은 ISO 8601 UTC 문자열)이 계약과 글자 그대로 일치한다.

### FR-05 — 저장 방식 교체 시 상위 계층 무변경 (명제 2 핵심)

- Given: `ISampleRepository`/`IOrderRepository`를 사용하는 동일한 호출 코드(상위 계층 대역)가 있다.
- When: 저장소 구현체를 구현 A에서 구현 B로 교체(주입)한다. 호출 코드는 한 줄도 수정하지 않는다.
- Then: 호출 코드는 컴파일·동작이 그대로 유지되며, A와 B 각각에서 FR-01~FR-03 결과가 동일하게 성립한다.

### FR-06 — NextOrderId 재시작 간 연속성

- Given: OrderId가 1부터 자동증가로 N건까지 발급되어 저장된 상태에서 프로세스가 종료된다.
- When: 새 프로세스를 시작하여 `NextOrderId()`를 호출한다.
- Then: 반환값은 N+1이며, 이전 세션에서 사용된 어떤 OrderId와도 중복되지 않는다.

### FR-07 — 최초 실행(빈 저장소) 초기화

- Given: 영속 매체(파일 등)가 아직 존재하지 않는다.
- When: 저장소 구현체를 최초로 생성·오픈한다.
- Then: `FindAll()`은 빈 배열을 반환하고, 이후 첫 기록 시 `schemaVersion=1`이 기록되며 예외 없이 정상 동작한다.

### FR-08 — 쓰기 중단에 대한 기존 데이터 보존

- Given: 이전에 정상 저장된 데이터가 영속 매체에 존재한다.
- When: 다음 쓰기 작업이 완료 전에 비정상 중단되었다고 가정할 수 있는 절차(예: 임시파일에 쓰고 교체하는 방식 중 교체 전 단계에서 중단)로 검증한다.
- Then: 기존에 정상 저장되어 있던 파일/데이터는 손상되거나 사라지지 않고 그대로 읽힌다.

### FR-09 — Update 후 재조회 일관성

- Given: 이미 저장된 Sample 또는 Order 레코드가 있다.
- When: `Update`로 필드를 변경하고, 이후 재시작한다.
- Then: 재시작 후 `FindById`는 변경된 값을 반환하며, 변경 전 값은 남아 있지 않다.
