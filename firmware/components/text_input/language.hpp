#pragma once
#include "hangul_input/dubeol.hpp"

namespace bridge::input {
// Editing language and host layout are independent. Shared keys don't
// require a switch. An unknown host never authorizes a text batch.
enum class Language : uint8_t { Unknown, Korean, English };
enum class Selection : uint8_t { Korean, English, EnglishWord, None };
enum class Switch : uint8_t { Manual, ControlSpace, Lang1 };
constexpr bool supported(Language l) {
    return l==Language::Korean || l==Language::English;
}
// Class IDs are local to a vocabulary. The existing G5M/G5S headers
// remain strictly Korean. A Latin classifier must opt in explicitly.
constexpr std::u32string_view alphabet(Language language) {
    switch(language) {
#ifndef MYOGLYPH_BASE
        case Language::Korean: return {symbols.data(),24};
#endif
        case Language::English: return U"abcdefghijklmnopqrstuvwxyz0123456789.,?!-_@/:'";
        default: return {};
    }
}
constexpr bool latin(char32_t c) {
    return (c>=U'a' && c<=U'z') || (c>=U'A' && c<=U'Z');
}
constexpr bool digit(char32_t c) { return c>=U'0' && c<=U'9'; }
constexpr Language required(char32_t c) {
    return latin(c)?Language::English:c>=128?Language::Korean:Language::Unknown;
}
constexpr Report ascii(char32_t c) {
    if(latin(c)) return key(4+(c|32)-U'a',c<=U'Z'?2:0);
    if(digit(c)) return key(c==U'0'?39:30+c-U'1');
    switch(c) {
        case U'-': return key(45);
        case U'_': return key(45,2);
        case U'@': return key(31,2);
        case U'/': return key(56);
        case U':': return key(51,2);
        case U'\'': return key(52);
        default: return {};
    }
}
inline Report stroke(char32_t c) {
    auto a=ascii(c);
    if(a.id) return a;
    auto k=encode(c);
    return k.second.id?Report{}:k.first;
}
struct Editor {
#ifdef MYOGLYPH_BASE
    Selection selection=Selection::None;
#else
    Selection selection=Selection::Korean;
#endif
    Language language() const {
        if(selection==Selection::None) return Language::Unknown;
        return selection==Selection::Korean?Language::Korean:Language::English;
    }
    bool accepts(char32_t c) const {
        if(selection==Selection::None) return false;
        if(c==U'|') return language()==Language::Korean;
        auto target=required(c);
        return target==Language::Unknown || target==language();
    }
    void accepted(char32_t c) {
        if(selection==Selection::EnglishWord && (c==U' ' || c==U'\n'))
            selection=Selection::Korean;
    }
};
}
