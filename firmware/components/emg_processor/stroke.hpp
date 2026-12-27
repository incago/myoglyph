#pragma once
#include "joined.hpp"
#include "irregular.hpp"

namespace bridge::emg {
// Activity-aligned features for G5S1 only. Preserve the variable duration of
// each stroke, but retain eight channel sums per packet instead of raw ADC.
class Strokes {
    Activity detector;
    JoinedBoundary boundary;
    IrregularBoundary adaptive;
    const BoundaryTree* model=nullptr;
    unsigned paceHint=0,recent=0;
    bool shared=false;
    bool irregular=false,joined=false,ready=false;
    static constexpr unsigned capacity=Activity::maximum+Activity::release;
    using Row=std::array<uint32_t,8>;
    std::array<Row,capacity> ring{};
    unsigned cursor=0;
    uint64_t started=0;
    bool active=false;
    unsigned trailing() const { return irregular?adaptive.retained:detector.trailingRest(); }
    bool extract(unsigned count,Features& features) const {
        if(count<Activity::minimum || count>Activity::maximum) return false;
        if(irregular && (adaptive.pivot<7 || adaptive.pivot>count-7)) return false;
        const auto first=(cursor+capacity-count-trailing())%capacity;
        std::array<uint32_t,64> bins{};
        uint32_t peak=0;
        // Integrate fractional packet overlaps. In adaptive mode resample
        // each phase separately into four bins regardless of duration.
        const unsigned mid=irregular?adaptive.pivot:count;
        const unsigned width=irregular?4:8;
        for(unsigned i=0;i<count;i++) {
            const auto &row=ring[(first+i)%capacity];
            const bool late=i>=mid;
            const unsigned n=late?count-mid:mid;
            const unsigned pos=(late?i-mid:i)*width;
            const unsigned bin=(late?4:0)+pos/n;
            const unsigned share=std::min(width,n-pos%n);
            for(unsigned c=0;c<8;c++) {
                bins[8*bin+c]+=share*row[c];
                if(share<width) bins[8*(bin+1)+c]+=(width-share)*row[c];
            }
        }
        if(irregular) {
            for(unsigned i=0;i<64;i++)
                bins[i]=uint32_t(uint64_t(bins[i])*32/(i<32?adaptive.pivot:count-adaptive.pivot));
        }
        for(auto v:bins) peak=std::max(peak,v);
        if(!peak) return false;
        for(unsigned i=0;i<64;i++) features[i]=(uint64_t(bins[i])*127+peak/2)/peak;
        return true;
    }
public:
    bool begin(Format f,unsigned mains=60,bool verifyQuiet=false,Cadence pace=Cadence::Standard,
               const BoundaryTree* tree=nullptr,unsigned typicalMs=0) {
        boundary={};
        ready=false;
        adaptive={};
        shared=pace==Cadence::Shared;
        setPace(typicalMs);
        recent=0;
        model=(shared || pace==Cadence::Learned)?tree:nullptr;
        irregular=shared || pace==Cadence::Irregular || pace==Cadence::Learned;
        if((shared || pace==Cadence::Learned) && (!model || !model->nodes || !model->count ||
           !model->threshold || model->threshold>255)) return false;
        joined=pace==Cadence::Joined;
        cursor=0;
        active=false;
        return detector.begin(f,mains,verifyQuiet,pace);
    }
    void setPace(unsigned ms) {
        paceHint=ms>=200 && ms<=875?(ms*128+500)/1000:0;
    }
    Reading push(const Packet &p,Features& out) {
        auto reading=detector.push(p);
        if(joined || irregular) {
            if(reading.event==Event::Ready) ready=true;
            else if(reading.event!=Event::None) { ready=false; boundary={}; adaptive={}; }
            else if(ready && joined) reading.event=boundary.push(p,reading.segment);
        }
        auto &row=ring[cursor];
        row.fill(0);
        for(unsigned i=8;i<128;i++)
            row[i%8]+=std::abs(int(p.adc[i])-int(p.adc[i-8]));
        if(irregular && ready && reading.event==Event::None)
            reading.event=adaptive.push(p,row,reading.segment,model,shared,paceHint?paceHint:recent,
                [&](unsigned ago)->const Row& { return ring[(cursor+capacity-ago)%capacity]; });
        cursor=(cursor+1)%capacity;
        switch(reading.event) {
            case Event::Start:
                active=true;
                started=p.seq+1-(shared?adaptive.packets():Activity::attack);
                break;
            case Event::Complete:
                if(!active || p.seq-started>=capacity ||
                   !extract(unsigned(p.seq-started+1)-trailing(),out))
                    reading.event=Event::Incomplete;
                else if(shared && adaptive.retained==1) {
                    unsigned n=unsigned(p.seq-started);
                    recent=recent?(recent*3+n)/4:n;
                }
                active=false;
                break;
            case Event::None: break;
            default: active=false; break;
        }
        return reading;
    }
    bool capturing() const {
        return active || detector.state()==State::Rising ||
               (irregular && adaptive.pending()) || (joined && boundary.pending());
    }
    unsigned estimatedDelay() const { return shared?adaptive.retained-1:0; }
    bool learnedEdge() const { return model && adaptive.learnedEdge; }
    Event finish() {
        active=ready=false;
        auto event=detector.finish();
        if((joined && boundary.pending()) || (irregular && adaptive.pending())) event=Event::Incomplete;
        boundary={};
        adaptive={};
        return event;
    }
};
static_assert(sizeof(Strokes)<7*1024);
}
