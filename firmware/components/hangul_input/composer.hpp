#pragma once
#include "text_input/language.hpp"

namespace bridge::hangul {
inline constexpr std::u32string_view initials=U"ㄱㄲㄴㄷㄸㄹㅁㅂㅃㅅㅆㅇㅈㅉㅊㅋㅌㅍㅎ";
inline constexpr std::u32string_view medials=U"ㅏㅐㅑㅒㅓㅔㅕㅖㅗㅘㅙㅚㅛㅜㅝㅞㅟㅠㅡㅢㅣ";
inline constexpr std::u32string_view finals=U" ㄱㄲㄳㄴㄵㄶㄷㄹㄺㄻㄼㄽㄾㄿㅀㅁㅂㅄㅅㅆㅇㅈㅊㅋㅌㅍㅎ";
inline constexpr std::u32string_view clusters=U"ㄳㄵㄶㄺㄻㄼㄽㄾㄿㅀㅄ";
inline constexpr std::u32string_view clusterParts=U"ㄱㅅㄴㅈㄴㅎㄹㄱㄹㅁㄹㅂㄹㅅㄹㅌㄹㅍㄹㅎㅂㅅ";
static_assert(initials.size()==19 && medials.size()==21 && finals.size()==28);
static_assert(clusterParts.size()==clusters.size()*2 && parts.size()==compounds.size()*2);

inline char32_t join(char32_t a,char32_t b,std::u32string_view inputs,std::u32string_view outputs) {
    for(size_t i=0;i<outputs.size();i++)
        if(inputs[2*i]==a && inputs[2*i+1]==b) return outputs[i];
    return 0;
}

// Expand one modern syllable into at most five physical two-set keys.
// A shifted ㄲ or ㅆ stays a single key, including in final position.
struct Keys {
    char32_t data[5]{};
    size_t size=0;
private:
    void expand(char32_t c) {
        auto i=compounds.find(c);
        if(i!=compounds.npos) {
            data[size++]=parts[2*i]; data[size++]=parts[2*i+1];
        } else if((i=clusters.find(c))!=clusters.npos) {
            data[size++]=clusterParts[2*i]; data[size++]=clusterParts[2*i+1];
        } else data[size++]=c;
    }
public:
    explicit Keys(char32_t c) {
        if(c>=U'가' && c<=U'힣') {
            unsigned n=c-U'가';
            expand(initials[n/(21*28)]);
            expand(medials[n/28%21]);
            if(n%28) expand(finals[n%28]);
        } else if(c!=U'\b' && (encode(c).first.id || clusters.find(c)!=clusters.npos)) expand(c);
    }
};

// Replay bounded input events so deletion reverses exactly one accepted event.
// The offset of the active syllable follows a consonant across resyllabification.
class Composer {
    char32_t lead=0,vowel=0,tail=0,left=0,right=0;
    size_t start=0;
    char32_t glyph() const {
        if(!lead || !vowel) return lead ? lead : vowel;
        return U'가'+(initials.find(lead)*21+medials.find(vowel))*28+(tail ? finals.find(tail) : 0);
    }
public:
    template<class Output>
    void compose(std::u32string_view input,Output emit) {
        auto flush=[&] {
            if(lead || vowel) emit(glyph(),start);
            lead=vowel=tail=left=right=0;
        };
        for(size_t i=0;i<input.size();i++) {
            const auto c=input[i];
            if(medials.find(c)!=medials.npos) {
                if(tail) {
                    // 학+ㄱ+ㅛ → 학교, but 아+ㄲ+ㅏ → 아까.
                    auto moved=right ? right : tail;
                    tail=left;
                    flush();
                    lead=moved; start=i-1;
                } else if(vowel) {
                    auto combined=join(vowel,c,parts,compounds);
                    if(!combined) combined=join(vowel,c,U"ㅏㅣㅑㅣㅓㅣㅕㅣㅘㅣㅝㅣ",U"ㅐㅒㅔㅖㅙㅞ");
                    if(combined) { vowel=combined; continue; }
                    flush();
                }
                if(!lead) start=i;
                vowel=c;
            } else if(initials.find(c)!=initials.npos) {
                if(lead && vowel && !tail && finals.find(c)!=finals.npos) {
                    tail=c;
                    continue;
                }
                if(tail) {
                    auto combined=join(tail,c,clusterParts,clusters);
                    if(!combined) combined=join(tail,c,U"ㄱㄱㅅㅅ",U"ㄲㅆ");
                    if(combined) { left=tail; right=c; tail=combined; continue; }
                } else if(lead && !vowel) {
                    auto combined=join(lead,c,U"ㄱㄱㄷㄷㅂㅂㅅㅅㅈㅈ",U"ㄲㄸㅃㅆㅉ");
                    if(combined) { lead=combined; continue; }
                }
                flush();
                lead=c; start=i;
            } else {
                flush();
                if(c!=U'|') emit(c,i);
            }
        }
        flush();
    }
};

struct Text {
    static constexpr size_t limit=96;
    std::array<char32_t,limit> data{};
    size_t size=0;
    std::u32string_view view() const { return {data.data(),size}; }
    // Display text is limited to modern Hangul, compatibility jamo and ASCII.
    template<size_t N> void utf8(char (&dest)[N]) const {
        size_t n=0;
        for(auto c:view()) {
            if(c<128 && n+1<N) dest[n++]=char(c);
            else if(c>=0x800 && c<=0xffff && n+3<N) {
                dest[n++]=char(0xe0|(c>>12));
                dest[n++]=char(0x80|((c>>6)&63));
                dest[n++]=char(0x80|(c&63));
            } else break;
        }
        dest[n]=0;
    }
    bool append(const char32_t *chars,size_t n) {
        if(!n || n>limit-size) return false;
        for(size_t i=0;i<n;i++) data[size++]=chars[i];
        return true;
    }
};

class Draft {
    Text raw;
public:
    void clear() { raw={}; }
    size_t size() const { return raw.size; }
    bool boundary() const { return raw.size && raw.data[raw.size-1]==U'|'; }
    bool erase(bool whole=false) {
        if(!raw.size) return false;
        size_t keep=raw.size-1;
        if(whole && !boundary()) {
            Composer{}.compose(raw.view(),[&](char32_t,size_t start){ keep=start; });
        }
        while(raw.size>keep) raw.data[--raw.size]=0;
        return true;
    }
    bool input(char32_t c) {
        if(c==U'\b') return erase();
        if(c==U'|') return raw.size && !boundary() && raw.append(&c,1);
        const Keys keys(c);
        return raw.append(keys.data,keys.size);
    }
    bool mixed(char32_t c) {
        if(bridge::input::ascii(c).id) return raw.append(&c,1);
        return input(c);
    }
    Text preview() const {
        Text out;
        Composer{}.compose(raw.view(),[&](char32_t c,size_t){ out.data[out.size++]=c; });
        return out;
    }
    // Re-encode the composed glyphs, e.g. ㅏ+ㅣ becomes the single ㅐ key.
    // A local boundary has no HID equivalent. Reject unrepresentable splits.
    bool plan(Text &out) const {
        out={};
        auto shown=preview();
        if(!shown.size) return false;
        for(auto c:shown.view()) {
            if(bridge::input::ascii(c).id) {
                if(!out.append(&c,1)) { out={}; return false; }
                continue;
            }
            const Keys keys(c);
            if(!out.append(keys.data,keys.size)) { out={}; return false; }
        }
        size_t n=0;
        bool same=true;
        Composer{}.compose(out.view(),[&](char32_t c,size_t) {
            if(n>=shown.size || shown.data[n]!=c) same=false;
            ++n;
        });
        if(!same || n!=shown.size) { out={}; return false; }
        return true;
    }
};
}
