#pragma once
#include <string_view>

namespace bridge::hangul::correction::grammar {
// Restrict particle rules to explicit noun stems. Never infer a name or a
// verb stem from a suffix alone (e.g. 사과 and 좋아요).
// Pronouns have contractions (내가, 제가, 누가). Protect the full form
// instead of treating an arbitrary suffix as an interchangeable particle.
inline bool common(std::u32string_view text) {
    constexpr std::u32string_view functionWords[]={
        U"나는",U"내가",U"나를",U"나도",U"너는",U"네가",U"너를",U"너도",
        U"저는",U"제가",U"저를",U"저도",U"그는",U"그가",U"그를",U"그도",
        U"누가",U"누구",U"어디",U"언제",U"무엇",U"왜",U"어떻게",U"얼마"
    };
    for(auto word:functionWords) if(text==word) return true;
    return false;
}
inline bool noun(std::u32string_view text) {
    constexpr std::u32string_view stems[]={
        U"주",U"달",U"오늘",U"내일",U"시간",U"시장",U"학교",U"회사",U"집",U"아침",U"점심",U"저녁",
        U"회의",U"약속",U"날씨",U"커피",U"가방",U"밥",U"메시지",U"전화",U"문자",
        U"한글",U"한국어",U"입력",U"필기",U"안경",U"밴드",U"친구",U"사람",U"주말"
    };
    for(auto stem:stems) if(text==stem) return true;
    return false;
}
inline char32_t particle(std::u32string_view stem,char32_t suffix) {
    if(!noun(stem)) return 0;
    constexpr std::u32string_view variants=U"은는이가을를과와";
    auto i=variants.find(suffix);
    if(i!=variants.npos) return variants[(i/2)*2+((stem.back()-U'가')%28==0)];
    return suffix==U'에' || suffix==U'도' || suffix==U'만'?suffix:0;
}
// Return a same-length correction, including the unchanged form for protection.
inline std::u32string_view ending(std::u32string_view token) {
    struct Form { std::u32string_view typo,correct; };
    constexpr Form forms[]={
        {U"할께요",U"할게요"},{U"갈께요",U"갈게요"},{U"볼께요",U"볼게요"},
        {U"만날께요",U"만날게요"},{U"연락할께요",U"연락할게요"},
        {U"보낼께요",U"보낼게요"},{U"확인할께요",U"확인할게요"},
        {U"할께",U"할게"},{U"갈께",U"갈게"},{U"되요",U"돼요"},
        {U"마실께요",U"마실게요"},{U"먹을께요",U"먹을게요"},{U"됐어여",U"됐어요"}
    };
    for(auto f:forms) if(token==f.typo || token==f.correct) return f.correct;
    return {};
}
}
