# CLAUDE.md — DataPersistence

이 저장소는 `docs/PRD.md`(FR-01~FR-09)로 정의된 범위만 구현하는 개인과제 PoC이며, 독립적으로 평가된다.

## 계약 (수정 금지)

- `docs/CONTRACT.md`는 다른 저장소(`SampleOrderSystem-SungkyungWOO-21021147`)에서 확정된 계약의 사본이다.
- 이 파일을 이 저장소에서 수정하지 않는다. 필드명/타입/열거값/포맷/시그니처는 글자 그대로 따른다.
- 계약을 고쳐야 할 것 같은 이유를 발견하면(예: 스키마가 요구사항을 못 담는다, 인터페이스 시그니처가 부족하다) 코드로 우회하지 말고 즉시 사용자에게 보고하고 멈춘다.
- CONTRACT.md 는 SampleOrderSystem 에서만 개정된다. 여기 것은 읽기 전용 사본이다.
- 계약 공백을 발견하면 코드로 우회하지 말고 BLOCKED 항목으로 보고하고 멈춘다.
- 작업 시작 시 CONTRACT.md 의 버전을 확인한다.

## 범위

- 구현 대상은 `docs/PRD.md`의 "In scope"(S1~S7) / FR-01~FR-09뿐이다.
- **PRD의 "Out of scope"에 있는 것을 구현하면 실패다.** 예: 주문 상태 전이 로직, 계산 로직(Yield/Shortage/생산량), 재고 상태 판정, UI, 다중 프로세스 동시성 처리, 스키마 마이그레이션, 암호화 등은 이 저장소에서 만들지 않는다.
- 범위가 애매하면 구현하기 전에 PRD를 먼저 확인하고, PRD에 없으면 사용자에게 확인한다.

## 빌드/테스트

```
msbuild DataPersistence.vcxproj /p:Configuration=Debug /p:Platform=x64
```

빌드된 실행 파일 실행으로 스모크 테스트를 겸한다. 전용 테스트 타겟이 추가되면 이 섹션을 그 한 커맨드로 갱신한다(커맨드는 항상 하나만 유지).

## 커밋 규칙

- [Conventional Commits](https://www.conventionalcommits.org/) 형식을 따른다: `feat:`, `fix:`, `refactor:`, `test:`, `docs:`, `chore:` 등.
- 1커밋 = 1논리변경. 여러 FR을 한 커밋에 묶지 않는다.
- 커밋 메시지 본문에 관련 FR-ID를 명시한다. 예: `feat: implement file-based ISampleRepository (FR-01, FR-04)`
- `docs/CONTRACT.md`를 수정하는 커밋은 만들지 않는다.
