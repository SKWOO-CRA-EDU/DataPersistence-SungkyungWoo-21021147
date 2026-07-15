#pragma once

// 계약에 없는 내부 유틸리티. CONTRACT.md v3 SS2 매핑 표를 그대로 코드로 옮긴 것뿐이며,
// wire format(SS3, 문자열)과 in-memory OrderRecord::status(SS7, OrderStatus enum) 사이의 변환을 맡는다.

#include <optional>
#include <string>

#include "Contracts.h"

// CONTRACT.md SS2 표와 정확히 일치해야 한다.
std::string ToWireString(OrderStatus status);

// 5개 열거값 문자열 중 하나가 아니면 std::nullopt를 반환한다(호출자가 StorageCorrupted로 승격시킬 신호).
std::optional<OrderStatus> FromWireString(const std::string& text);
