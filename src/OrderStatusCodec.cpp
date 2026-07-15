#include "OrderStatusCodec.h"

std::string ToWireString(OrderStatus status) {
    switch (status) {
        case OrderStatus::Reserved:  return "RESERVED";
        case OrderStatus::Rejected:  return "REJECTED";
        case OrderStatus::Producing: return "PRODUCING";
        case OrderStatus::Confirmed: return "CONFIRMED";
        case OrderStatus::Release:   return "RELEASE";
    }
    return {};
}

std::optional<OrderStatus> FromWireString(const std::string& text) {
    if (text == "RESERVED")  return OrderStatus::Reserved;
    if (text == "REJECTED")  return OrderStatus::Rejected;
    if (text == "PRODUCING") return OrderStatus::Producing;
    if (text == "CONFIRMED") return OrderStatus::Confirmed;
    if (text == "RELEASE")   return OrderStatus::Release;
    return std::nullopt;
}
