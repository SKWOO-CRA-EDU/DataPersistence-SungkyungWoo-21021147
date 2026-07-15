# DESIGN — DataPersistence PoC 저장소 설계

> 근거: `docs/CONTRACT.md`(v3, 수정 금지), `docs/PRD.md`. 구현은 아직 없다. 이 문서는 설계만 기술한다.
> CONTRACT v3 최상단 "동결 선언": v3 시점으로 저장소 계층 인터페이스는 동결되었다. 이후 개정은 새 도메인 요구 발생 시에만.

## 0-A. v1 → v2 대조 요약 (이전 기록, 변경 없음)

> 근거: CONTRACT CHANGELOG v2 행, v2 §5 코드 블록.

1. `ISampleRepository`에 `Delete(sampleId) -> bool` 추가. 존재하지 않으면 `false` 반환(주석에 명문화). 참조무결성 검증은 "호출자(Model/Controller) 책임"(ADR-C2).
2. `IOrderRepository`는 Delete를 의도적으로 갖지 않음을 명문화(ADR-C3) — 누락이 아닌 설계 결정.
3. 문서 메타데이터(버전 헤더, CHANGELOG) 신설. §1~§4, §6 내용 자체는 v1과 동일.
4. `Add`/`Update`(Sample·Order 공통)는 v1과 동일하게 `void`로 유지됨 — v2에서는 바뀌지 않음.

## 0-B. v2 → v3 대조 요약

> 근거: `docs/CONTRACT.md` CHANGELOG v3 행(263행), §2/§3/§4/§5/§6/§7/§9 본문. 아래는 모두 그 문서 텍스트에 근거한다.

CHANGELOG v3 행 자체가 변경 사유를 명시한다: "AUDIT-CONTRACT-v2.md(B-02 재감사) 42행 전체를 (a)표현/(b)불가능화/(c)범위밖선언 중 하나로 닫음." 즉 이 저장소가 이전에 제기한 B-02(오류 채널 부재)가 v3 개정의 직접 동기다. §5~§9를 v2와 대조하면 다음이 바뀌었다.

1. **실패를 3범주로 재정의**(§5.1, ADR-E1): `[R]` 정상 결과(부재는 실패 아님, `optional`/`vector`) · `[D]` 도메인 거부(`WriteOutcome`) · `[F]` 치명(예외 3종, 앱 경계에서 1회 포착 후 종료).
2. **오류 어휘 6개 확정**(§5.2):
   ```cpp
   enum class WriteOutcome { Ok, NotFound, DuplicateKey };
   class StorageUnavailable : public std::runtime_error {};   // 읽거나 쓸 수 없음
   class StorageCorrupted   : public std::runtime_error {};   // 읽었으나 해석 불가/불변식 위반
   class SchemaVersionMismatch : public std::runtime_error {}; // 버전 불일치
   ```
   구현 라이브러리의 예외(`std::ios_base::failure`, `std::filesystem::filesystem_error` 등)나 파일시스템 용어가 이 6개 밖으로 새어나오면 결함(ADR-E2) — Repository 구현체가 반드시 재포장한다.
3. **`Add`/`Update`(Sample·Order 공통), `Delete`(Sample)의 반환 타입이 `void`/`bool` → `WriteOutcome`으로 변경**(§7). Add는 `DuplicateKey`, Update/Delete는 `NotFound`를 표현할 수 있다.
4. **`Exists` 제거**(ADR-E3) — `ISampleRepository`에서 완전히 삭제. v2까지 있던 `Exists(sampleId)`가 v3 코드 블록에는 없다.
5. **`NextOrderId` 제거**(ADR-E4) — `IOrderRepository`에서 완전히 삭제. 주석: "채번(자동증가 정수, ADR-Q15는 유지)은 도메인 서비스(Model)의 책임이다: Model이 `FindAll()`로 기존 최대 orderId를 구해 +1 하고, `Add()`의 `DuplicateKey`가 최종 방어선이 된다."
6. **`FindByStatus` 인자가 `string` → `OrderStatus` 열거형으로 변경**(§2, ADR-E6) — "열거값 외 문자열 입력이라는 실패 상황 자체를 컴파일 타임에 불가능하게 만든다."
7. **`IOrderRepository::FindBySampleId(sampleId)` 신설**(ADR-E7) — Model이 §5.3의 참조무결성 확인에 사용.
8. **참조무결성 수임자를 Model 단독으로 확정**(§5.3, ADR-E8) — "Controller가 아니다"라고 명시. v2의 "호출자(Model/Controller)" 병기를 좁힌 것.
9. **Repository 검증 범위 표 신설**(§5.4): 검증하는 것 = 키 유일성(Add) · 대상 존재(Update/Delete) · 저장 매체 상태. 검증하지 않는 것 = 참조무결성 · 상태 전이 적법성 · 수량 범위 · 그 밖의 모든 도메인 규칙.
10. **불변식 신설**(§6): 모든 `OrderStatus`에 대한 `FindByStatus` 크기의 합 = `FindAll` 크기. 저장된 `Order.status`는 §2의 5개 열거값 중 하나. 위반 시 `StorageCorrupted`(ADR-E10).
11. **비범위 절 신설**(§9): 스키마 마이그레이션 없음(버전 다르면 `SchemaVersionMismatch` 후 종료, 변환 안 함) · 부분 손상 복구 없음(레코드 하나만 깨져도 저장소 전체를 `StorageCorrupted`로 간주, 조용한 스킵 금지) · 외부 조작 중복 탐지는 보장 안 함 · 동시 쓰기는 가정하지 않음(단일 writer).
12. **`OrderRecord.status` 필드 타입이 `std::string` → `OrderStatus`(enum)로 변경**(§7 struct) — 단, 영속 파일(wire format, §3)에는 여전히 문자열로 저장된다(§2의 매핑 표 그대로). 즉 in-memory 구조체와 on-disk 표현이 이제 다른 타입이다.
13. 문서 최상단에 "동결 선언" 추가.

## 1. BLOCKED 판정 갱신 — B-02

### B-02 — 저장소 계층의 실패를 알리는 표준 채널이 인터페이스에 없음 — ✅ **해제(RELEASED), v3**

- **v2 시점까지 없었던 것**: `Add`/`Update`가 `void`라 "대상 없음"/"중복 키"/"저장 파일 손상"/"버전 불일치"를 알릴 공통 규약이 계약에 전혀 없었다.
- **v2 기준으로 만족할 수 없었던 요구사항**: 명제 2("저장 방식을 교체해도 상위 계층은 바뀌지 않는다")를 실패 경로까지 포함해 완전히 만족시키는 것.
- **해제 근거(v3 §5, §7)**: `[R]`/`[D]`/`[F]` 3범주와 오류 어휘 6개(`WriteOutcome{Ok,NotFound,DuplicateKey}` + `StorageUnavailable`/`StorageCorrupted`/`SchemaVersionMismatch`)가 확정되었고, "각 범주의 관용구는 정확히 하나"(§5.1)이며 "구현 라이브러리 예외가 이 6개 밖으로 새어나오면 결함"(ADR-E2)이라고 명시했다. 모든 Repository 메서드의 반환/예외 규약이 계약 문서 자체에 고정되어, 어떤 구현체를 쓰든 상위 계층이 받는 실패 신호의 타입과 의미가 동일해진다.
- **잔여 여부**: 없음. 아래 §3에서 이 어휘로 모든 실패 시나리오를 다시 답한다.

B-01(Delete 부재, v2에서 해제)과 합쳐 BLOCKED 목록은 현재 비어 있다.

## 2. 최소 2개 구현체 구조

CONTRACT §7의 `ISampleRepository` / `IOrderRepository`는 시그니처만 확정되어 있고 구현은 저장소 자유이므로, 인터페이스 뒤에 아래 두 구현을 둔다.

```
ISampleRepository  <──implements──  InMemorySampleRepository   (테스트용)
                    <──implements──  FileSampleRepository       (실제 영속)

IOrderRepository   <──implements──  InMemoryOrderRepository    (테스트용)
                    <──implements──  FileOrderRepository        (실제 영속)
```

- 상위 계층은 인터페이스 포인터/참조만 보유한다. 어떤 구현을 주입하느냐는 생성 지점(main 또는 팩토리 함수 1곳)에서만 결정된다 — 이것이 명제 2의 구조적 근거다(PRD FR-05). §1(B-02 해제)에 따라 이제 이 보장은 실패 경로에도 적용된다: 두 구현 모두 같은 `WriteOutcome`/예외 3종만 표면화해야 한다.
- `InMemory*`는 메모리에만 보관하고 파일 I/O가 없다. 단위테스트용.
- `File*`는 CONTRACT §3 스키마로 디스크에 영속화한다.
- 두 구현 모두 §5.2 어휘 외의 타입(라이브러리 예외, `std::exception` 등)을 외부로 노출하지 않는다 — 이는 구현별 자유가 아니라 계약이 강제하는 공통 규약이다(ADR-E2).

### 2.1 공유 문서(schemaVersion 단일화)

CONTRACT §3의 `RootDocument`는 `schemaVersion` 하나 아래 `samples[]`와 `orders[]`를 함께 담는 단일 문서다. `FileSampleRepository`와 `FileOrderRepository`가 각자 파일을 쓰면 `schemaVersion` 중복·원자성 불일치가 생기므로, 계약에 없는 내부 컴포넌트 `JsonDocumentStore`가 파일 전체의 load/save를 소유하고 두 Repository가 그 `shared_ptr`를 통해 자신의 배열만 조작한다(자기 감사 §5-1).

`InMemory*`도 대칭성을 위해 공유 인메모리 문서 구조체 + 두 얇은 어댑터 모양을 취하되, 디스크에는 쓰지 않는다.

### 2.2 라이브러리 예외 재포장 경계

`JsonDocumentStore`가 모든 파일 I/O·파싱을 전담하므로, ADR-E2가 요구하는 "재포장"은 이 컴포넌트의 공개 메서드 경계 한 곳에서 수행한다: 내부에서 발생하는 모든 예외(`std::ios_base::failure`, JSON 파서 자체 예외 등)를 `catch (...)`로 포착해 상황에 맞는 `StorageUnavailable`/`StorageCorrupted`/`SchemaVersionMismatch`로 다시 던진다. `FileSampleRepository`/`FileOrderRepository`는 `JsonDocumentStore`가 이미 재포장한 예외를 그대로 전파하기만 하면 된다(자기 감사 §5-11).

## 3. 스키마 버전 필드

CONTRACT §3의 `schemaVersion : int = 1`을 `JsonDocumentStore`가 로드 시 최초로 읽는다. 지원 버전은 `1`뿐이다.

- 저장된 값이 `1`과 다르면 `SchemaVersionMismatch`를 던지고 변환하지 않는다 — 이제 이것은 계약이 직접 지정한 동작이다(§3 "저장된 값이 프로그램이 아는 버전과 다르면 로더는 `SchemaVersionMismatch`를 던지고 종료한다", §9).

## 4. 실패 시나리오 대응 (v3 어휘로 갱신)

| 시나리오 | 대응 |
|---|---|
| **저장 파일이 없는 최초 실행** | `JsonDocumentStore` open 시 파일 존재 여부만 확인한다. 없으면 예외 없이 메모리상에서 `schemaVersion=1, samples=[], orders=[]`로 초기화한다(`[R]` — 부재는 실패가 아니다). 파일 자체는 최초 쓰기(`Add`/`Update`/`Delete`가 `WriteOutcome::Ok`를 낼 때) 시점에 생성된다(lazy write). `FindAll()`은 그 사이 빈 벡터를 정상 반환한다. |
| **저장 도중 프로세스가 죽어 파일이 반쯤 쓰인 상태** | 두 경우로 나뉜다(§0-B의 새 어휘로 표현). **(a) 쓰기 호출 자체가 완료되지 못한 경우**(디스크 공간 부족, 권한 거부 등으로 임시 파일 작성이나 원자적 교체가 실패): 그 `Add`/`Update`/`Delete` 호출에서 동기적으로 `StorageUnavailable`을 던진다 — 실제 파일은 원자적 교체(임시 파일 + `ReplaceFileW`/`MoveFileExW`) 덕분에 직전 스냅샷 그대로 남아 손상되지 않는다. **(b) 다음 실행 시 실제 파일 자체가 진짜로 반쯤 쓰여 있는 것을 발견한 경우**(원자적 교체가 어떤 이유로 깨진 드문 경우): 로드 시 파싱이 실패하므로 `StorageCorrupted`를 던진다. §9("부분 손상 복구 없음")에 따라 레코드 일부만 건너뛰고 나머지를 반환하지 않는다 — 파일 전체를 손상으로 취급한다. |
| **저장 파일이 손상되었거나 파싱 불가능한 경우** | `JsonDocumentStore` 로드 단계에서 파싱 실패, 또는 §6 불변식 위반(Order.status가 5개 열거값 밖, 또는 `FindByStatus` 합 ≠ `FindAll` 크기가 관찰되는 내부 모순) 시 `StorageCorrupted`를 던진다(§6, ADR-E10). 데이터를 추측·복구하지 않고, 레코드 일부만 건너뛰지 않는다(§9). 파일 자체를 삭제·덮어쓰지 않고 보존한다(자기 감사 §5-10). |
| **존재하지 않는 ID에 대한 read** | `FindById`는 `[R]` 범주, `std::optional<...>`을 반환하므로 없으면 `std::nullopt` — 예외 없음. |
| **존재하지 않는 ID에 대한 update (Sample/Order)** | `[D]` 범주. `Update`가 `WriteOutcome::NotFound`를 반환한다(§7 주석 "대상 없음 시 NotFound"). 예외를 던지지 않는다 — 계약이 직접 지정한 동작이므로 더 이상 내 판단이 아니다. |
| **존재하지 않는 ID에 대한 delete (Sample)** | `[D]` 범주. `Delete`가 `WriteOutcome::NotFound`를 반환한다(§7 주석). v2 때는 `bool`(`false`)이었으나 v3에서 `WriteOutcome`으로 승격되었을 뿐 의미는 동일 — 파일/메모리 상태 변경 없음(자기 감사 §5-9, 계속 유지). |
| **존재하지 않는 ID에 대한 delete (Order)** | `IOrderRepository`에 Delete가 없다(ADR-C3, 변경 없음) — 시나리오 자체가 발생하지 않는다. |
| **이미 존재하는 ID로 create (Sample/Order Add)** | `[D]` 범주. `Add`가 `WriteOutcome::DuplicateKey`를 반환한다(§7 주석 "키 중복 시 DuplicateKey"). 중복 판정은 Repository 내부 저장소 상태를 직접 조회해 수행한다 — 공개 `Exists`는 v3에서 제거되었으므로(ADR-E3) 어차피 이를 경유할 수 없고, 애초에 같은 객체 내부 판단이라 외부 메서드가 필요하지도 않았다. Order의 `orderId` 중복도 동일하게 `Add`가 최종 방어선 역할을 한다(§7 `IOrderRepository` 주석, ADR-E4) — Model이 `FindAll()`로 최대값+1을 계산해 채번하고, 혹시 경합/버그로 중복이 오면 이 `Add`가 `DuplicateKey`로 거부한다. |

## 5. Exists / NextOrderId 제거에 따른 설계 변경 (v3, ADR-E3/E4)

### 5.1 Exists 제거

이전 설계(v2 시점 자기 감사 항목)는 `ISampleRepository::Add`의 중복 검사를 "공개 `Exists(sampleId)` 호출"로 기술했다. v3는 `Exists`를 인터페이스에서 완전히 제거했다(ADR-E3). 영향:

- **Sample**: `FileSampleRepository`/`InMemorySampleRepository`의 `Add` 구현은 공개 메서드를 호출하는 대신, 자신이 들고 있는 내부 저장소(맵/벡터)를 직접 조회해 중복 여부를 판단한다. 이는 애초에 같은 클래스 내부의 사적 상태 접근이므로 공개 `Exists`가 있었어도 굳이 그것을 경유할 필요는 없었다 — 제거로 인한 설계상 손실은 없다.
- 상위 계층(Model 등)이 사전에 존재 여부를 확인하고 싶다면 `FindById`(반환된 `optional`의 `has_value()`)로 대체한다. 이 저장소가 상위 계층 코드를 갖고 있지 않으므로 이 대체는 이 설계 문서의 책임 범위가 아니지만, 참고로 기록해 둔다.

### 5.2 NextOrderId 제거

이전 설계는 `IOrderRepository`가 채번(자동증가 OrderId 발급)까지 책임진다고 암묵적으로 가정했다(v1/v2 계약에 `NextOrderId()`가 선언되어 있었으므로). v3는 이 메서드를 제거하고 채번 책임을 Model로 넘겼다(ADR-E4, §7 주석).

- **영향**: `FileOrderRepository`/`InMemoryOrderRepository`는 채번 카운터·"다음 ID" 상태를 내부에 가질 필요가 없다. 저장소가 여전히 책임지는 것은 `Add(order)` 호출 시 `orderId` 중복을 검사해 `DuplicateKey`를 반환하는 것뿐이다(§4 표 마지막 행) — 이것은 채번 로직이 아니라 §7이 명시한 통상적인 Add 중복 검사와 동일한 메커니즘이다.
- **PRD 영향(참고, 이 설계 문서 범위 밖의 후속 조치 필요)**: `docs/PRD.md`의 FR-06("NextOrderId 재시작 간 연속성")은 이제 존재하지 않는 메서드를 전제로 한다. 이 설계 문서는 CONTRACT만 대상으로 하므로 PRD 자체를 여기서 고치지 않는다 — 승인자에게 별도로 보고한다(§6 참조).

## 6. 자기 감사 — 계약에 없는데 내 판단으로 메운 곳 (v3 갱신)

> 이전(v2) 자기 감사 목록을 v3 계약과 대조해 다시 정리한다. 계약이 이번에 직접 답을 준 항목은 "해소됨"으로 표시하고 남겨 두되, 더 이상 내 판단이 아님을 밝힌다. 여전히 계약이 규정하지 않아 내가 채운 항목만 번호를 유지한다.

1. **단일 공유 문서(`JsonDocumentStore`) 채택** — *(유지)* CONTRACT는 여전히 `ISampleRepository`/`IOrderRepository`가 파일을 공유해야 하는지 명시하지 않는다. 내 판단으로 도입.
2. **최초 파일 생성 시점을 lazy로 결정** — *(유지)* 계약은 파일 생성 시점을 규정하지 않는다.
3. ~~손상된 파일 발견 시 예외 이름을 직접 정의~~ — **해소됨(v3)**: 예외 타입 이름(`StorageCorrupted`)은 이제 계약 §5.2가 직접 지정한다. 더 이상 내 판단이 아니다.
4. ~~schemaVersion 불일치를 손상 케이스와 별도 예외로 구분~~ — **해소됨(v3)**: `SchemaVersionMismatch`가 계약이 직접 지정한, `StorageCorrupted`와 구분되는 별도 타입이다(§5.2, §3).
5. ~~Update 대상 없음 → 예외~~ — **해소됨(v3)**: 계약이 `WriteOutcome::NotFound` 반환을 직접 지정한다(§7). "예외를 던질지 no-op할지"라는 v2 시점의 내 판단 자체가 무효화되고 계약이 답을 줬다.
6. ~~Add 중복 키 → 예외, Order는 FindById로 대체 확인~~ — **부분 해소(v3)**: "무엇을 반환하는가"(`WriteOutcome::DuplicateKey`)는 계약이 지정한다. 다만 "그 판정을 어떻게 계산하는가"(공개 메서드 경유 없이 내부 상태를 직접 조회)는 여전히 내 구현 판단이다 — §5.1에 남긴다: **내부 저장소를 직접 조회해 중복을 판정한다는 것** 자체는 계약이 지정하지 않은 내 선택이다.
7. ~~Repository가 CreatedAt 불변·Status 전이 규칙 등을 강제하지 않고 상위 계층을 신뢰~~ — **해소됨(v3)**: 계약 §5.4(검증 범위 표)와 §9(비범위 표)가 "참조무결성·상태 전이 적법성·수량 범위·그 밖의 모든 도메인 규칙은 Repository가 검증하지 않는다"를 직접 명시한다. 더 이상 내 판단이 아니라 계약의 명문 규정이다.
8. **원자적 교체의 구체 메커니즘(Windows `ReplaceFileW`/`MoveFileExW` + temp 파일) 선택** — *(유지)* 계약은 "원자적 교체 구현은 저장소 자유"라고 위임했으므로 구체 API 선택은 여전히 내 몫이다.
9. **Delete가 대상 없음(`NotFound`)일 때 파일 쓰기를 생략** — *(유지, v3에서도 미규정)* 계약은 "대상 없음 시 NotFound"라고만 규정하고, 그 경우 파일 쓰기 시도 여부는 규정하지 않는다. 상태 불변이므로 쓰기도 생략한다는 것은 내 선택이다.
10. **손상 파일 자체(바이트)를 삭제하지 않고 보존한다는 정책** — *(신규 분리, §3와 동일 판단이지만 명시적으로 분리)* 계약은 `StorageCorrupted`를 던지라고만 규정할 뿐, 손상된 실제 파일을 어떻게 다룰지(보존/삭제/백업)는 규정하지 않는다. 사후 분석을 위해 보존하기로 한 것은 내 판단이다.
11. **라이브러리 예외 재포장 지점을 `JsonDocumentStore` 경계 한 곳으로 통일** — *(신규)* ADR-E2는 "재포장해야 한다"는 원칙만 규정하고 어느 계층 경계에서 할지는 규정하지 않는다. `JsonDocumentStore` 공개 메서드 경계 한 곳에서 일괄 처리하기로 한 것은 내 판단이다(§2.2).
12. **OrderStatus enum ↔ wire 문자열 변환 검증을 로드 시점에 파일 전체 단위로 수행** — *(신규)* 계약 §6은 "위반되면 StorageCorrupted"라는 결과만 규정한다. 이 검증을 레코드 파싱 즉시 개별적으로 할지, 전체 로드 후 한꺼번에 할지는 규정하지 않는다 — §9("부분 손상 복구 없음")과 일관되도록 전체 로드 후 파일 전체를 판단 단위로 삼기로 한 것은 내 판단이다.

이 외에 다시 읽어봐도 추가로 발견된, 조용히 메운 지점은 없다.

## 7. 여전히 막힌 것 (BLOCKED)

없음. B-01(v2에서 해제), B-02(v3에서 해제) 모두 해소되었고, v3 본문을 다시 훑어도 이 저장소가 답하지 못하는 새로운 계약 공백은 발견하지 못했다.

다만 별도로 보고할 사항(계약 공백은 아니지만 후속 조치 필요): `docs/PRD.md` FR-06이 이제 존재하지 않는 `NextOrderId()`를 전제로 하고 있어(§5.2) PRD 자체의 갱신이 필요하다. 이는 CONTRACT 공백이 아니라 이 저장소의 PRD가 낡은 것이므로, 승인자 지시가 있을 때 별도로 손본다 — 이번 설계 갱신 범위에는 포함하지 않았다.
