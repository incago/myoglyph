#include "hangul_input/correction.hpp"
#include <cassert>
#include <string>
#include <cstdio>
using namespace bridge::hangul::correction;
using namespace bridge::hangul;
using Test=std::u32string_view;

int main() {
    // Force two wraps with maximum-length custom words, then reuse the slots.
    Corrector ring;
    assert(ring.add(U"가나다라마바사아"));
    assert(ring.remember(U"가나다라마바사아 가나다라마바사아")==1);
    for(int i=0;i<3;i++) {
        assert(ring.suggest(U"가나다라마바사아가나다라마바사아가나다라마바사아"));
        assert(ring.get(0)->text.view()==U"가나다라마바사아 가나다라마바사아 가나다라마바사아");
        assert(!ring.suggest(U"가나다라마바사아가나다라마바사아가나다라마바사아가"));
        assert(!ring.suggest(U"힣힣힣힣힣힣힣힣힣힣"));
    }
    Corrector engine;
    auto check=[&](Test input,Test expected,unsigned why) {
        assert(engine.suggest(input)>0);
        auto &choice=*engine.get(0);
        char s[300];
        choice.text.utf8(s);
        if(choice.text.view()!=expected) std::fprintf(stderr,"unexpected %s\n",s);
        assert(choice.text.view()==expected && (choice.why&why)==why);
    };
    auto str=[](unsigned id) {
        auto word=words[id].view();
        return std::u32string(word.begin(),word.end());
    };
    // Mechanical perturbations of our own dictionary, not measured EMG errors.
    unsigned mutations=0;
    constexpr Test swaps=U"ㄱㅋㄴㄹㄷㅌㅂㅍㅈㅊ";
    for(unsigned i=0;i<std::size(words);++i) {
        assert(index(words[i].view())==int(i));
        const auto original=str(i);
        assert(!engine.suggest(original));
        if(original.size()<2) continue;
        for(unsigned j=0;j<original.size();j++) {
            auto changed=original;
            const auto code=original[j]-U'가';
            auto k=swaps.find(initials[code/588]);
            if(k==Test::npos) continue;
            changed[j]=U'가'+initials.find(swaps[k^1])*588+code%588;
            if(index(std::u16string(changed.begin(),changed.end()))>=0) continue;
            check(changed,original,Edit);
            ++mutations;
        }
    }
    std::printf("PASS  %u synthetic initial consonant swaps in built-in words\n",mutations);
    for(auto p:pairs) {
        const auto a=str(p.left),b=str(p.right);
        check(a+b,a+U" "+b,Space|Context);
        assert(!engine.suggest(a+U" "+b));
    }
    check(U"안녕하새요!",U"안녕하세요!",Edit);
    check(U"감사합니디",U"감사합니다",Edit);
    check(U"오늘날씨가좋다",U"오늘 날씨가 좋다",Space|Context);
    check(U"지금어디야?",U"지금 어디야?",Space);
    check(U"한근입력",U"한글 입력",Space|Edit);
    check(U"한그",U"한글",Edit);
    check(U"한글ㄴ  오늘날씨가정말좋아요!",U"한글ㄴ  오늘 날씨가 정말 좋아요!",Space);
    check(U"남은 시잔",U"남은 시간",Context);
    check(U"전통 시잔",U"전통 시장",Context);
    check(U"시잔 구경",U"시장 구경",Context);
    check(U"전통시잔",U"전통 시장",Context|Space|Edit);
    check(U"시잔",U"시간",Edit);
    assert(engine.get(1)->text.view()==U"시장" && !engine.get(3));
    check(U"오늘낤시가정말좋아요",U"오늘 날씨가 정말 좋아요",Space|Boundary);
    check(U"낤시",U"날씨",Boundary);
    check(U"오눌 날씨가 졸아요!",U"오늘 날씨가 좋아요!",Sentence|Context|Edit);
    check(U"오눌날씨가졸아요",U"오늘 날씨가 좋아요",Sentence|Space|Edit);
    check(U"내일 학교 에 갈께요.",U"내일 학교에 갈게요.",Grammar|Space|Edit);
    check(U"한글 를 입력합니디",U"한글을 입력합니다",Grammar|Space|Edit);
    check(U"커피을 마실께요",U"커피를 마실게요",Grammar|Edit);
    check(U"학교은  오늘도",U"학교는  오늘도",Grammar);
    check(U"남은 시잔, 전통 시잔!",U"남은 시간, 전통 시장!",Sentence);
    check(U"전통 시잔 구겅",U"전통 시장 구경",Sentence|Context);
    check(U"전통시잔구겅",U"전통 시장 구경",Sentence|Space|Edit);
    check(U"감사합니디! 안녕하새요.",U"감사합니다! 안녕하세요.",Sentence);
    for(Test s:{U"오늘 날씨가 좋아요.",U"오늘은 회사에 갈게요.",U"내일 학교에 갈게요.",
                U"친구와 커피를 마셔요",U"학교 가",U"오늘  날씨가 좋아요",U"한글을 입력합니다"})
        assert(!engine.suggest(s));
    assert(!engine.remember(U"한글, 학교") && !engine.remember(U"한글  학교"));
    assert(engine.remember(U"한글 학교")==1);
    check(U"한글학교",U"한글 학교",Personal|Space);
    engine=Corrector{};
    Hint hints[]={{U'ㅅ',0,70},{U'ㅣ',0,30},{U'ㅈ',0,80},{U'ㅏ',0,17},{U'ㄴ',U'ㅇ',9}};
    assert(engine.suggest(U"시잔",hints,5)>=2 && engine.get(0)->text.view()==U"시장");
    assert(engine.get(0)->why&Runner);
    hints[4].gap=85;
    assert(engine.suggest(U"시잔",hints,5)>=2 && engine.get(0)->text.view()==U"시간");
    hints[4].gap=3;
    hints[1].first=U'ㅏ';
    assert(engine.suggest(U"시잔",hints,5)>=2 && engine.get(0)->text.view()==U"시간");
    assert(engine.suggest(U"시잔",hints,0)>=2);
    engine.prefer(U"시장");
    check(U"시잔",U"시장",Personal);
    check(U"남은 시잔",U"남은 시간",Context);
    assert(engine.add(U"다람쥐"));
    check(U"다람주",U"다람쥐",Personal);
    assert(engine.add(U"한근"));
    for(Test s:{U"",U"한근",U"시간",U"시장",U"남은 시장",U"한글 입력!",U"한글학교",U"ㄱㄴ",U"안녕하세요"})
        assert(engine.suggest(s)==0 && !engine.get(0));
    assert(!engine.add(U"") && !engine.add(U"가 나") && !engine.add(U"가나다라마바사아자"));
    for(unsigned i=0;i<10;i++) { char32_t c=U'괘'+i; assert(engine.add({&c,1})); }
    assert(!engine.add(U"추가"));
    Text large;
    for(unsigned i=0;i<15;i++) large.append(U"한글",2);
    large.append(U"지금어디야",5);
    assert(!engine.suggest(large.view()));
    large={};
    for(unsigned i=0;i<15;i++) large.append(U"한 ",2);
    for(unsigned i=0;i<9;i++) large.append(U"한",1);
    large.append(U" 한근",3);
    assert(!engine.suggest(large.view()));
    large.size=96;
    assert(!engine.suggest(large.view()));
    for(char32_t c=U'가';c<=U'힣';++c) {
        Basic b(c);
        assert(b.size>=2 && b.size<=7);
        for(unsigned j=0;j<b.size;j++) assert(bridge::symbols.find(b.data[j])<24);
    }
    std::printf("PASS  Korean correction, context, spaces, runner-up, local preferences. %zu words, %zu pairs, %zu B tables, %zu B state\n",
        std::size(words),std::size(pairs),sizeof(words)+sizeof(pairs),sizeof(engine));
}
