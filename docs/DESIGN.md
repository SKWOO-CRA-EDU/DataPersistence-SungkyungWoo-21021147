# DESIGN — DataPersistence PoC 저장소 설계

> 근거: `docs/CONTRACT.md`(수정 금지), `docs/PRD.md`. 구현은 아직 없다. 이 문서는 설계만 기술한다.

## 1. 최소 2개 구현체 구조

CONTRACT §5의 `ISampleRepository` / `IOrderRepository`는 시그니처만 확정되어 있고 구현은 저장소 자유이므로, 인터페이스 뒤에 아래 두 구현을 둔다.

```
ISampleRepository  <──implements──  InMemorySampleRepository   (테스트용)
                    <──implements──  FileSampleRepository       (실제 영속)

IOrderRepository   <──implements──  InMemoryOrderRepository    (테스트용)
                    <──implements──  FileOrderRepository        (실제 영속)
```

- 상위 계층은 인터페이스 포인터/참조만 보유한다. 어떤 구현을 주입하느냐는 생성 지점(main 또는 팩토리 함수 1곳)에서만 결정된다 — 이것이 "저장 방식을 교체해도 상위 계층은 바뀌지 않는다"(명제 2)의 구조적 근거다(PRD FR-05).
- `InMemory*`는 `std::vector`/`std::unordered_map` 등으로 메모리에만 보관하고 파일 I/O가 없다. 단위테스트에서 실제 디스크 없이 상위 로직을 검증하는 용도.
- `File*`는 CONTRACT §3 스키마로 디스크에 영속화한다(PRD FR-01~FR-04, FR-06~FR-09).

### 1.1 공유 문서(schemaVersion 단일화) 문제

CONTRACT §3의 `RootDocument`는 `schemaVersion` 하나 아래 `samples[]`와 `orders[]`를 함께 담는 **단일 문서**다. 그런데 인터페이스는 `ISampleRepository`/`IOrderRepository`로 분리되어 있다. `FileSampleRepository`와 `FileOrderRepository`가 각자 별도 파일을 쓰면 `schemaVersion` 필드가 두 벌 생기거나 두 파일 간 원자성이 어긋난다.

→ 설계: 계약에 없는(이 저장소 자유 영역인) `JsonDocumentStore`라는 내부 컴포넌트를 두어, 파일 전체(RootDocument)의 load/save를 이 컴포넌트 하나가 소유한다. `FileSampleRepository`/`FileOrderRepository`는 이 store의 `shared_ptr`를 각각 들고 있으면서 자신이 담당하는 배열(`samples`/`orders`)만 조작하고, 변경 시 store 전체를 저장(원자적 교체)하도록 위임한다. 이렇게 하면 `schemaVersion`은 store가 한 곳에서만 관리하고, 파일도 한 번의 원자적 교체로 두 엔티티가 항상 같은 스냅샷을 유지한다.

`InMemory*` 구현도 대칭성을 위해 같은 모양(공유 인메모리 문서 구조체 + 두 얇은 어댑터)으로 두되, 디스크에는 쓰지 않는다.

## 2. 스키마 버전 필드

CONTRACT §3의 `schemaVersion : int = 1`을 `JsonDocumentStore`가 로드 시 최초로 읽는다.

- 지원 버전은 현재 `1`뿐이다(PRD O10: 마이그레이션 로직은 범위 밖).
- 로드된 값이 `1`이 아니면 "손상"과는 별개로 **"지원하지 않는 스키마 버전"** 임을 나타내는 명확히 구분된 예외를 던진다. 파싱은 성공했지만 의미적으로 이 PoC가 다룰 수 없는 데이터라는 뜻이며, 마이그레이션을 몰래 흉내 내지 않는다.

## 3. 실패 시나리오 대응

| 시나리오 | 대응 |
|---|---|
| **저장 파일이 없는 최초 실행** | `JsonDocumentStore` open 시 파일 존재 여부만 확인한다. 없으면 예외를 던지지 않고 메모리상에서 `schemaVersion=1, samples=[], orders=[]`로 초기화된 상태를 만든다(PRD FR-07). 파일 자체는 최초 `Add`/`Update`(최초 저장 시점)에 비로소 생성된다(lazy write). `FindAll()`은 그 사이 빈 배열을 정상 반환한다 — 예외적 상태가 아니라 유효한 시작 상태로 취급한다. |
| **저장 도중 프로세스가 죽어 파일이 반쯤 쓰인 상태** | 애초에 발생하지 않도록 쓰기 경로를 설계한다(PRD FR-08): 항상 임시 파일(`data.json.tmp`)에 전체 내용을 쓰고 flush/close한 뒤, OS 원자적 교체(Windows에서는 `ReplaceFileW` 또는 `MoveFileExW(MOVEFILE_REPLACE_EXISTING)`)로 실제 파일명 위에 덮어씌운다. 실제 파일명은 교체가 끝난 순간에만 갱신되므로 "반쯤 쓰인 실제 파일"은 구조적으로 나올 수 없다. 프로세스가 임시 파일 작성 중 죽으면 실제 파일은 직전의 정상 스냅샷 그대로 남고, 다음 실행 시 남아있는 고아 `.tmp`는 로더가 참조하지 않으며 다음 저장 시 덮어써진다. |
| **저장 파일이 손상되었거나 파싱 불가능한 경우** | `JsonDocumentStore` 로드 단계에서 파싱 실패 시 데이터를 추측·복구하지 않고 즉시 예외(`RepositoryCorruptDataException`)를 던진다. 손상 파일은 삭제하거나 덮어쓰지 않고 그대로 보존한다(사후 분석 가능하도록). 이 예외를 받은 뒤 무엇을 할지(빈 상태로 새로 시작할지, 사용자에게 알리고 중단할지)는 상위 계층의 정책 결정이며 이 PoC 범위 밖이다 — 저장소는 "판단하지 않고 알리기만" 한다. |
| **존재하지 않는 ID에 대한 read** | `FindById`는 계약상 이미 `std::optional<SampleRecord>`/`std::optional<OrderRecord>` 반환 타입이므로, 없으면 예외 없이 `std::nullopt`를 반환한다 — 인터페이스 시그니처 자체가 이 케이스를 위해 설계되어 있다. |
| **존재하지 않는 ID에 대한 update** | 계약의 `Update`는 반환값이 없는 `void`라 성공/실패를 알릴 채널이 없다. 조용히 no-op 처리하면 "갱신됐다고 믿었는데 사실 안 됐다"는 더 위험한 실패를 낳으므로, 존재하지 않는 ID로 `Update` 호출 시 방어적으로 예외(`RepositoryNotFoundException`)를 던지는 것으로 설계한다. 시그니처를 바꾸지 않는 구현 내부의 동작 결정이므로 계약 수정에 해당하지 않는다. |
| **존재하지 않는 ID에 대한 delete** | **CONTRACT §5에는 Sample/Order 어느 인터페이스에도 Delete/Remove 메서드가 없다.** 이 시나리오는 현재 계약상 아예 발생할 수 없는 연산이다. 계약에 없는 메서드를 이 저장소가 임의로 추가하는 것은 계약 수정에 해당하므로 하지 않는다. → **보고**: delete 관련 요구가 실제로 필요하다면 계약(CONTRACT.md) 쪽에서 먼저 확정되어야 할 사안이며, 이 저장소가 조용히 우회 구현할 사안이 아니다. |
| **이미 존재하는 ID로 create(Add)** | Sample은 계약이 `Exists(sampleId)`를 제공하고 §1.2에 "고유" 불변식을 명시하므로, `Add` 호출 시 내부적으로 `Exists`를 먼저 확인해 이미 있으면 예외(`RepositoryDuplicateKeyException`)를 던진다. Order는 `OrderId`가 저장소의 `NextOrderId()`로만 발급되는 것이 정상 경로이므로 중복 발생은 프로그래밍 오류에 해당한다 — 동일하게 방어적으로 예외를 던진다. 두 경우 모두 시그니처는 그대로 두고 구현 내부 동작만 정의하므로 계약 수정이 아니다. |

## 4. 계약 관련 보고 사항 (미결)

Delete 시나리오는 CONTRACT.md의 두 인터페이스 어디에도 대응 메서드가 없어 이 설계로는 답할 수 없다. 코드로 우회(예: 몰래 `Remove` 메서드 추가)하지 않고 여기서 멈추고 보고한다 — delete 기능이 실제로 필요하면 계약을 먼저 확정하는 저장소 쪽에 문의가 필요하다.
