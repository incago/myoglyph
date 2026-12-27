#include "hangul_input/correction.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
using namespace bridge::hangul::correction;

int main() {
    constexpr std::u32string_view inputs[]={
        U"전통 시잔", U"오눌 날씨가 졸아요!", U"오늘낤시가정말좋아요",
        U"내일 학교 에 갈께요.", U"시잔 구겅", U"오늘 날씨가 정말 좋아요",
        U"전통시잔구겅", U"내일오후에만나요"
    };
    Corrector proof;
    using Clock=std::chrono::steady_clock;
    double times[9];
    uint32_t checksum=0;
    for(auto &time:times) {
        const auto start=Clock::now();
        for(int i=0;i<500;i++) for(auto s:inputs) {
            auto count=proof.suggest(s);
            checksum=checksum*31+count;
            for(unsigned j=0;j<count;j++) {
                auto &c=*proof.get(j);
                checksum=checksum*31+c.score+c.why;
                for(auto ch:c.text.view()) checksum=checksum*31+ch;
            }
        }
        time=std::chrono::duration<double,std::micro>(Clock::now()-start).count()/(500*std::size(inputs));
    }
    std::sort(std::begin(times),std::end(times));
    std::printf("corrector %zu B, dictionary %zu B, host median %.2f us/input, checksum %08x\n",
        sizeof(proof),sizeof(words)+sizeof(pairs),times[4],unsigned(checksum));
}
