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

## 4. BLOCKED — 계약 공백으로 답하지 못한 항목

> 계약 저장소에서 확정될 때까지 아래 항목은 해결책을 제안하지 않는다. 새 계약 버전이 오기 전까지 구현하지 않는다.

### B-01 — Delete/Remove 연산이 인터페이스에 없음

- **무엇이 계약에 없는가**: CONTRACT §5의 `ISampleRepository`, `IOrderRepository` 어디에도 Delete/Remove에 해당하는 메서드가 선언되어 있지 않다.
- **그것이 없으면 어떤 요구사항을 만족할 수 없는가**: "존재하지 않는 ID에 대한 delete" 실패 시나리오 자체에 답할 수 없다(연산이 없으니 실패 동작도 정의할 수 없다). 나아가 삭제를 요구하는 어떤 상위 계층 요구사항도 이 저장소로는 수행할 수 없다.
- **계약이 어떤 조건을 만족하면 해제되는가**: CONTRACT §5에 Delete(또는 이에 상응하는) 메서드의 시그니처(이름/파라미터/반환 타입)와 그 의미(물리 삭제인지 논리 삭제인지, 대상이 없을 때의 규약 포함)가 명시되면 해제된다.

### B-02 — 저장소 계층의 실패를 알리는 표준 채널이 인터페이스에 없음

- **무엇이 계약에 없는가**: `Add`, `Update`는 반환 타입이 `void`다. "대상 ID 없음"(Update), "이미 존재하는 ID"(Add), "저장 파일 손상", "지원하지 않는 schemaVersion" 같은 실패를 호출자에게 알릴 공통 규약(예외 타입 체계, 에러 코드, `expected`/`optional` 반환 등 무엇이든)이 계약에 전혀 정의되어 있지 않다.
- **그것이 없으면 어떤 요구사항을 만족할 수 없는가**: "저장 방식을 교체해도 상위 계층은 바뀌지 않는다"(명제 2)를 실패 경로까지 포함해 완전히 만족시킬 수 없다. 서로 다른 구현체가 같은 실패를 서로 다른 방식(다른 예외 타입, 다른 동작)으로 알리면, 그 실패를 처리하는 상위 계층 코드는 구현을 바꿀 때마다 함께 바뀌어야 하므로 명제 2가 정상 경로(happy path)에서만 성립하고 실패 경로에서는 보장되지 않는다.
- **계약이 어떤 조건을 만족하면 해제되는가**: CONTRACT에 저장소 계층의 실패를 알리는 공통 규약(예외 타입 이름/계층 구조, 또는 반환 규약)이 명시되면 해제된다.

## 5. 자기 감사 — 계약에 없는데 내 판단으로 메운 곳

> B-01(Delete)은 스스로 걸러 위 BLOCKED로 옮겼다. 아래는 그와 별개로, 답을 낼 수 있다는 이유로 조용히 내 판단으로 채운 지점들이다. 각 항목은 "계약 수정 없이도 구현 가능"하다는 점에서 BLOCKED는 아니지만, 계약이 규정하지 않은 것을 내가 임의로 결정했다는 사실 자체는 숨기지 않는다.

1. **단일 공유 문서(`JsonDocumentStore`) 채택** — CONTRACT §3은 `RootDocument` 하나에 `schemaVersion`·`samples[]`·`orders[]`가 함께 있는 모양만 보여줄 뿐, `ISampleRepository`/`IOrderRepository`가 파일을 공유해야 하는지는 명시하지 않는다. 두 저장소가 파일을 따로 쓰면 `schemaVersion`이 중복되거나 두 파일 간 원자성이 어긋난다고 내가 판단해서 공유 컴포넌트를 도입했다.
2. **최초 파일 생성 시점을 lazy로 결정** — 계약은 파일이 언제 생성되어야 하는지 규정하지 않는다. open 시 즉시 빈 파일을 쓰는 eager 방식도 가능했으나, 최초 `Add`/`Update` 시점에 생성하는 lazy 방식을 내가 선택했다.
3. **손상된 파일 발견 시 "예외를 던지고 원본을 보존한다"는 정책** — 계약은 파싱 실패 시 동작을 규정하지 않는다. 자동 백업, 자동 삭제 후 재생성, 조용한 빈 상태 전환 등 다른 선택지도 있었으나 내가 "예외 후 보존"으로 정했다.
4. **schemaVersion 불일치를 손상 케이스와 별도 예외로 구분** — 계약은 `schemaVersion` 필드가 "로더 마이그레이션 분기용"이라고만 밝히고, 지원하지 않는 버전을 만났을 때의 동작은 규정하지 않는다. 손상(파싱 불가)과 버전 불일치(파싱은 됨)를 구분해서 다르게 다루기로 한 것은 내 판단이다.
5. **Update 대상 없음 → `RepositoryNotFoundException`** — `Update`가 `void`라 실패를 알릴 채널이 계약에 없다(B-02와 직결). no-op으로 조용히 무시하는 대안도 있었으나, 갱신 실패를 침묵시키는 쪽이 더 위험하다고 판단해 예외를 던지기로 정했다. 예외 타입 이름 자체도 내가 만든 것이다.
6. **Add 중복 키 → `RepositoryDuplicateKeyException`, Order는 `FindById`로 대체 확인** — `Add`도 `void`라 중복 시 동작이 계약에 없다(B-02와 직결). 덮어쓰기(upsert)로 처리하는 대안도 있었으나 "거부"로 정했다. 또한 `IOrderRepository`에는 Sample과 달리 `Exists`가 없어서, `FindById`의 존재 여부로 대체 확인하기로 한 것도 내 판단이다(계약이 지시한 방법이 아니다).
7. **CONTRACT §1.3/§4의 불변식(CreatedAt 불변, REJECTED/RELEASE 이후 필드 변경 금지, Status 전이 규칙)을 저장소가 강제하지 않고 상위 계층을 신뢰한다는 경계 설정** — 계약은 이 불변식들이 지켜져야 한다고만 말할 뿐, 어느 계층이 강제할 책임을 지는지는 명시하지 않는다. PRD O2/O5에서 "검증·전이 로직은 상위 계층 책임"이라고 이미 범위를 그어두긴 했지만, 그 경계를 이 저장소 설계에 실제로 적용해 "저장소는 들어온 값을 그대로 믿고 저장한다"고 결정한 것은 내 판단이며, 계약이 명시적으로 그렇게 하라고 말한 것은 아니다.
8. **원자적 교체의 구체 메커니즘(Windows `ReplaceFileW`/`MoveFileExW` + temp 파일) 선택** — 계약은 "원자적 교체 구현은 저장소 자유"라고 명시적으로 위임했으므로 이 자체는 계약 위반이 아니지만, 구체적으로 어떤 OS API·파일명 규칙을 쓸지는 전적으로 내 선택이었다는 점을 밝혀 둔다.

이 외에 추가로 발견된, 조용히 메운 지점은 없다.
