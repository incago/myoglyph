#pragma once
#include <array>
#include <cstdint>
namespace bridge {
struct Report {
    uint8_t id, length;
    std::array<uint8_t, 8> data;
    Report release() const { return {id, length, {}}; }
};
constexpr Report key(uint8_t code, uint8_t modifiers = 0) {
    return {1, 8, {modifiers, 0, code}};
}
constexpr Report mouse(int8_t x, int8_t y, int8_t wheel = 0, uint8_t buttons = 0) {
    return {2, 4, {buttons, uint8_t(x), uint8_t(y), uint8_t(wheel)}};
}
constexpr Report consumer(uint16_t usage) {
    return {3, 2, {uint8_t(usage), uint8_t(usage >> 8)}};
}
}
