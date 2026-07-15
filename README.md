# DataPersistence

## 이 PoC가 증명하는 명제

프로세스를 종료했다가 재시작해도 데이터는 완전히 동일하고, 저장 방식(구현체)을 교체해도 상위 계층 코드는 바뀌지 않는다.

## 이 저장소가 담당하는 위치

이 저장소는 4개 PoC 저장소(ConsoleMVC, DataPersistence, DataMonitor, DummyDataGenerator) 중 하나이며, `docs/CONTRACT.md`(SampleOrderSystem 저장소에서 개정되는 계약의 읽기 전용 사본, 현재 v3)가 선언한 저장소(Repository) 계층 인터페이스 — `ISampleRepository` / `IOrderRepository` — 를 실제로 구현하는 조각이다.

- **다루는 것**: Sample/Order 레코드의 저장·조회·수정·삭제, 파일 영속화(스키마 버전 포함), 재시작 간 데이터 동일성, 실패를 계약이 정한 어휘(`WriteOutcome`, `StorageUnavailable`/`StorageCorrupted`/`SchemaVersionMismatch`)로 표현하는 것.
- **다루지 않는 것**: UI, 주문 상태 전이·재고 계산 등 도메인 규칙, 참조무결성 검증 — 이런 것은 `ConsoleMVC`(Model/Controller)의 책임이며, 이 저장소는 요청받은 대로 데이터를 저장/조회하는 것 이상을 하지 않는다.

설계 근거와 결정 과정은 `docs/DESIGN.md`, 기능 요구사항은 `docs/PRD.md`, 계약 원문은 `docs/CONTRACT.md`를 참조. 커밋/작업 규칙(계약 읽기 전용, Conventional Commits, FR-ID 참조, 비범위 구현 금지)은 `CLAUDE.md`에 있다.

## 구조

```
main.cpp                       스모크 테스트 진입점(전용 테스트 프레임워크 대신 빌드 산출물이 검증을 겸함)
src/
  Contracts.h                  CONTRACT.md v3 SS2/SS5/SS7의 사본 — 구조체/enum/예외/인터페이스 선언
  OrderStatusCodec.*            OrderStatus enum <-> 영속 문자열("RESERVED" 등) 매핑
  MiniJson.*                    RootDocument 전용 최소 JSON 파서/직렬화기(범용 라이브러리 미사용, 비범위 참조)
  JsonDocumentStore.*            RootDocument 전체의 load/save를 소유하는 내부 컴포넌트 — 원자적 교체,
                                 schemaVersion 검증, WriteOutcome 기반 CRUD
  FileRepositories.*             ISampleRepository/IOrderRepository의 File 구현체(JsonDocumentStore 위 어댑터)
  InMemoryRepositories.*          같은 인터페이스의 두 번째(인메모리) 구현체 — 테스트/구현 교체 증명용
docs/
  CONTRACT.md                   저장소 계약 원문(읽기 전용 사본, 수정 금지)
  PRD.md                        기능 요구사항(FR-01~FR-09, Given/When/Then)
  DESIGN.md                     설계 결정, BLOCKED 이력, 자기 감사 기록
```

## 빌드

```
msbuild DataPersistence.vcxproj /p:Configuration=Debug /p:Platform=x64
```

## 테스트

전용 테스트 프레임워크는 두지 않았다(PoC 범위). 빌드된 실행 파일 자체가 스모크 테스트를 겸한다:

```
x64\Debug\DataPersistence.exe
```

`ISampleRepository`/`IOrderRepository` 인터페이스만으로 짜인 동일한 CRUD 시나리오를 `InMemory` 구현체와 `File` 구현체 양쪽에 실행해 명제 2(구현 교체)를, `File` 구현체는 `JsonDocumentStore`를 파괴 후 같은 파일 경로로 재생성해 프로세스 재시작을 시뮬레이션함으로써 명제 1(재시작 후 동일성)을 보인다. 모든 검사가 통과하면 종료 코드 0, 실패한 검사가 있으면 개수를 출력하고 종료 코드 1을 반환한다.

## 실행 예시

```
> x64\Debug\DataPersistence.exe
DataPersistence smoke test

== InMemory 구현체 ==
  [OK]   Sample Add(S1) -> Ok
  [OK]   Sample Add(S1) 중복 -> DuplicateKey
  ...
  [OK]   Sample Delete 이후 FindById -> nullopt

== File 구현체 (재시작 전) ==
  [OK]   Sample Add(S1) -> Ok
  ...
  [OK]   재시작 후 Order(1).status == Confirmed 유지 (명제 1)
  [OK]   재시작 후에도 Sample(S1) 삭제 상태 유지

전체 통과.
```

exit code: `0`

## 무엇을 의도적으로 만들지 않았는가 (비범위)

`docs/PRD.md`(범위 §2.2)와 `docs/CONTRACT.md`(§9)에 근거한 의도적 비범위. 각 항목의 "왜"까지 함께 남긴다.

| 만들지 않은 것 | 이유 |
|---|---|
| UI, Controller, Model의 도메인 로직(주문 상태 전이, Yield/생산량 계산 등) | ConsoleMVC의 책임. 이 저장소는 레코드를 있는 그대로 저장/조회할 뿐, 비즈니스 규칙을 알지 못한다. |
| 참조무결성 검증(Sample 삭제 시 Order가 참조 중인지) | CONTRACT.md §5.3/§5.4가 이를 Model의 책임으로 명문화했다. `ISampleRepository::Delete`는 물리적 제거만 한다. |
| 상태 전이 적법성 검증 | CONTRACT.md §5.4/§4가 Repository의 검증 범위 밖으로 명시했다. |
| 수량 범위·필드 유효성 검증(AvgProductionTime>0 등) | 상위 계층(Model)이 등록 시점에 거부한다고 가정한다 — Repository는 이미 유효한 레코드가 들어온다고 가정한다. |
| 스키마 마이그레이션 | CONTRACT.md §9: 버전이 다르면 `SchemaVersionMismatch`를 던지고 종료한다. 변환 로직은 의도적으로 두지 않았다 — 잘못된 변환이 조용한 데이터 손상보다 나쁠 수 있다는 판단. |
| 부분 손상 레코드 복구(일부만 건너뛰고 나머지 반환) | CONTRACT.md §9: 레코드 하나만 깨져도 저장소 전체를 `StorageCorrupted`로 취급한다. 조용한 스킵은 은닉된 데이터 손실이 된다. |
| 다중 프로세스 동시 쓰기, 파일 잠금 | CONTRACT.md §9: 쓰기 프로세스는 하나로 가정한다(DataMonitor 등 다른 저장소는 읽기 전용). 잠금 프로토콜을 설계하는 것은 이 PoC의 증명 대상(재시작 동일성, 구현 교체 무변경)과 무관하다. |
| 네트워크/원격/DB 서버 연동, 암호화, 백업/버전 이력, undo | PRD 비범위(O9, O12, O13). PoC가 증명해야 할 두 명제와 관련이 없다. |
| 성능/대용량 벤치마크 | PRD 비범위(O11). 정확성(round-trip 동일성)이 이 PoC의 유일한 목표이며, 규모는 증명 대상이 아니다. |
| 일반 목적 JSON 라이브러리 도입 | CONTRACT.md §3이 파일 형식을 저장소 자유로 뒀고, 고정된 스키마 하나만 읽고 쓰면 되므로, 외부 의존성(vcpkg 등 패키지 관리자 도입)을 새로 들이는 대신 이 스키마 전용의 최소 파서(`src/MiniJson.*`)를 직접 두었다 — 빌드 시스템에 새 의존성을 추가하는 것 자체가 별도 승인이 필요한 변경이라고 판단했다. |
| `IOrderRepository::Delete`, `NextOrderId`, `Exists` | CONTRACT.md v3가 이 세 메서드를 인터페이스에서 제거했다(ADR-C3/E3/E4) — Order는 하드 삭제를 지원하지 않고(감사 추적 보존 목적), 채번과 존재 확인은 Model의 책임으로 넘어갔다. 이 저장소가 우회로 제공하지 않는다. |

## 계약 관계

`docs/CONTRACT.md`, `docs/PRD.md`는 이 저장소에서 읽기 전용이며 수정하지 않는다. 계약 공백을 발견하면 코드로 우회하지 않고 보고 후 멈춘다 — 이 과정에서 실제로 발견되어 계약 쪽에서 해소된 두 항목(Delete 연산 부재, 실패 신호 표준 채널 부재)의 기록은 `docs/DESIGN.md`에 남아 있다.
