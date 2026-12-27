#pragma once
#include "bluetooth_hid/report.hpp"
#include <string_view>
namespace bridge {
// First 24 indices are also the training vocabulary. Uppercase means Left Shift.
inline constexpr std::u32string_view symbols = U"ㄱㄴㄷㄹㅁㅂㅅㅇㅈㅊㅋㅌㅍㅎㅏㅑㅓㅕㅗㅛㅜㅠㅡㅣㄲㄸㅃㅆㅉㅐㅒㅔㅖ";
inline constexpr std::string_view layout = "rsefaqtdwczxvgkijuhynbmlREQTWoOpP";
inline constexpr std::u32string_view compounds = U"ㅘㅙㅚㅝㅞㅟㅢ";
inline constexpr std::u32string_view parts = U"ㅗㅏㅗㅐㅗㅣㅜㅓㅜㅔㅜㅣㅡㅣ";
struct Sequence { Report first{}, second{}; };
inline Sequence encode(char32_t c) {
#ifndef MYOGLYPH_BASE
    auto i = symbols.find(c);
    if (i != symbols.npos) {
        char letter = layout[i];
        return {key(4 + ((letter | 32) - 'a'), letter < 'a' ? 2 : 0), {}};
    }
    auto j = compounds.find(c);
    if (j != compounds.npos)
        return {encode(parts[j*2]).first, encode(parts[j*2+1]).first};
#endif
    switch(c) {
        case U' ': return {key(44), {}};
        case U'\n': return {key(40), {}};
        case U'\b': return {key(42), {}};
        case U'.': return {key(55), {}};
        case U',': return {key(54), {}};
        case U'?': return {key(56, 2), {}};
        case U'!': return {key(30, 2), {}};
        default: return {};
    }
}
static_assert(symbols.size() == layout.size());
}
