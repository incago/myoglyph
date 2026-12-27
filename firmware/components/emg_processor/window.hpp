#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
namespace bridge {
struct Format {
    unsigned hz, channels, bits, batch, encoding;
    bool supported() const { return hz==2048 && channels==8 && bits==16 && batch==16 && encoding==0; }
};
struct Packet {
    uint64_t seq, us;
    std::array<uint16_t,128> adc;
};
inline bool consecutive(uint64_t seq,uint64_t us,const Packet &p) {
    return p.seq>seq && p.seq-seq==1 && p.us>us && p.us-us>=7000 && p.us-us<=8600;
}
using Features=std::array<int8_t,64>;
// 64 packets = 0.5 s. Each feature is waveform length over 1/16 s.
// Keep ADC units unsigned. Only accept frames from an already checked transport.
class Window {
    std::array<uint32_t,64> sums{};
    std::array<uint16_t,8> previous{};
    uint64_t seq=0, us=0;
    unsigned count=0;
    bool ok=false;
public:
    void start(Format f) { *this=Window{}; ok=f.supported(); }
    bool push(const Packet &p) {
        if (!ok || count>=64 || (count && !consecutive(seq,us,p))) return ok=false;
        for (unsigned i=0;i<128;i++) {
            unsigned c=i%8;
            if (count || i>=8) {
                int diff=int(p.adc[i])-previous[c];
                sums[count/8*8+c]+=diff<0 ? -diff : diff;
            }
            previous[c]=p.adc[i];
        }
        seq=p.seq; us=p.us; ++count; return true;
    }
    bool finish(Features &out) const {
        if (!ok || count!=64) return false;
        auto peak=*std::max_element(sums.begin(),sums.end());
        if (!peak) return false;
        for(unsigned i=0;i<64;i++) out[i]=(127*sums[i]+peak/2)/peak;
        return true;
    }
};
}
