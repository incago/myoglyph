#pragma once
#include "window.hpp"
#include <cmath>

namespace bridge::emg {

// Fixed for 2048 Hz. Normalized biquads in transposed direct form II.
// w=2*pi*f/2048, a=sin(w)/(2Q), denominator [1+a,-2cos(w),1-a].
// HP/LP use Q=1/sqrt(2), notch uses Q=12. Coefficients include 1/(1+a).
struct Coeff { float b0,b1,b2,a1,a2; };
inline constexpr Coeff high20={.957539834f,-1.915079668f,.957539834f,-1.913275989f,.916883347f};
inline constexpr Coeff low450={.239304085f,.478608169f,.239304085f,-.223175017f,.180391355f};
inline constexpr Coeff notch50={.993673727f,-1.964011161f,.993673727f,-1.964011161f,.987347454f};
inline constexpr Coeff notch60={.992431064f,-1.951328849f,.992431064f,-1.951328849f,.984862127f};

class Filter {
    struct Stage {
        float z1=0,z2=0;
        float step(float x,const Coeff &k) {
            float y=k.b0*x+z1;
            z1=k.b1*x-k.a1*y+z2;
            z2=k.b2*x-k.a2*y;
            return y;
        }
    };
    Stage high,low,notch;
    int base=-1;
public:
    float push(uint16_t adc,unsigned mains) {
        if(base<0) base=adc;
        float y=low.step(high.step(float(int(adc)-base),high20),low450);
        return mains ? notch.step(y,mains==50 ? notch50 : notch60) : y;
    }
};

enum class State { Disabled, Calibrating, Idle, Rising, Active, Recovery };
enum class Event { None, Ready, Start, Complete, Short, Long, Gap, Clipped, Flat, Incomplete, Unsupported };
enum class Cadence { Standard, Rapid, Joined, Irregular, Learned, Shared };
struct Segment {
    uint64_t startUs=0,endUs=0; // Exclusive end at the first sustained quiet packet.
    float peakRatio=0;
    uint8_t channels=0;
};
struct Reading {
    State state=State::Disabled;
    Event event=Event::None;
    std::array<float,8> rms{};
    float ratio=0;
    Segment segment{};
    uint8_t faults=0;
};

// One instance per verified stream. No heap, model, keyboard, or wall clock.
// The first half second must be rest. Defaults are synthetic test parameters.
class Activity {
public:
    static constexpr unsigned calibration=64, attack=4, release=10, minimum=8, maximum=192;
    static constexpr float on=4.f,off=2.f;
private:
    std::array<Filter,8> filters{};
    std::array<float,8> noise{},changeNoise{};
    std::array<unsigned,8> still{};
    std::array<uint16_t,8> last{};
    State phase=State::Disabled;
    Cadence cadence=Cadence::Standard;
    unsigned rawRest=0;
    unsigned mains=0, warm=0, length=0, loud=0, quiet=0;
    uint64_t seq=0,us=0;
    bool seen=false,checkQuiet=false;
    Segment candidate{};

    void calibrate() {
        filters={}; noise={}; changeNoise={}; still={};
        phase=State::Calibrating;
        warm=length=loud=quiet=rawRest=0;
        candidate={};
        seen=false;
    }
    Event advance(const Packet &p,Reading &r,const float (&change)[8]) {
        if(phase==State::Calibrating) {
            // Leave the first 125 ms for transients. Measure each channel separately.
            if(++warm>16) for(unsigned c=0;c<8;c++) {
                noise[c]+=r.rms[c]/(calibration-16);
                changeNoise[c]+=change[c]/(calibration-16);
            }
            if(warm<calibration) return Event::None;
            for(auto &floor:noise) floor=std::max(floor,2.f);
            for(auto &floor:changeNoise) floor=std::max(floor,2.f);
            phase=State::Idle;
            return Event::Ready;
        }
        uint8_t mask=0;
        // Filter ringing alone can bridge two otherwise distinct movements.
        // Raw rest requires quiet on every channel.
        bool rawQuiet=checkQuiet;
        for(unsigned c=0;c<8;c++) {
            if(change[c]>=2*changeNoise[c]) rawQuiet=false;
            float ratio=r.rms[c]/noise[c];
            r.ratio=std::max(r.ratio,ratio);
            // A single spike can ring through the notch for many packets.
            // Count only packets with independent motion in the unfiltered ADC.
            if(ratio>=on && change[c]>=2*changeNoise[c]) mask|=1u<<c;
        }
        // The selected continuous decoder owns all boundaries after calibration.
        // Keep filtering and the transport / ADC fault checks above it.
        if(cadence==Cadence::Joined || cadence==Cadence::Irregular || cadence==Cadence::Learned || cadence==Cadence::Shared) return Event::None;
        if(phase==State::Recovery) {
            quiet=r.ratio<off ? quiet+1 : 0;
            if(quiet>=release) phase=State::Idle;
            return Event::None;
        }
        if(phase==State::Idle) {
            if(!mask) {
                // Slowly follow a quiet baseline only. Never learn a stroke as rest.
                if(r.ratio<off) for(unsigned c=0;c<8;c++) {
                    noise[c]=std::max(2.f,noise[c]+(r.rms[c]-noise[c])/256);
                    changeNoise[c]=std::max(2.f,changeNoise[c]+(change[c]-changeNoise[c])/256);
                }
                return Event::None;
            }
            phase=State::Rising;
            candidate={p.us,0,0,0};
            length=loud=quiet=rawRest=0;
        }
        if(phase==State::Rising && !mask) {
            phase=State::Idle;
            return Event::None;
        }
        ++length;
        if(mask) ++loud;
        candidate.peakRatio=std::max(candidate.peakRatio,r.ratio);
        candidate.channels|=mask;
        if(phase==State::Rising) {
            if(loud<attack) return Event::None;
            phase=State::Active;
            r.segment=candidate;
            return Event::Start;
        }
        if(r.ratio<off || rawQuiet) {
            if(!quiet) candidate.endUs=p.us;
            ++quiet;
        } else {
            quiet=0;
            candidate.endUs=0;
        }
        if(length-quiet>maximum) {
            phase=State::Recovery;
            r.segment=candidate;
            return Event::Long;
        }
        // Allow early release only after sustained activity and a clean raw
        // pause. A filter-only dip cannot shorten the normal release time.
        // A short raw pause followed by renewed activity is ambiguous.
        // Do not submit a potentially merged stroke to the classifier.
        if(cadence==Cadence::Rapid && rawRest>=2 && mask) {
            phase=State::Recovery;
            quiet=0;
            r.segment=candidate;
            return Event::Incomplete;
        }
        rawRest=rawQuiet ? rawRest+1 : 0;
        const bool early=cadence==Cadence::Rapid && loud>=24 && rawRest>=4;
        if(quiet<release && !early) return Event::None;
        phase=State::Idle;
        r.segment=candidate;
        return loud>=minimum ? Event::Complete : Event::Short;
    }
public:
    bool begin(Format f,unsigned notchHz=60,bool verifyQuiet=false,Cadence pace=Cadence::Standard) {
        cadence=pace;
        checkQuiet=verifyQuiet || pace==Cadence::Rapid;
        calibrate();
        mains=notchHz;
        if(!f.supported() || (mains && mains!=50 && mains!=60)) phase=State::Disabled;
        return phase!=State::Disabled;
    }
    unsigned trailingRest() const { return quiet; }
    State state() const { return phase; }
    const std::array<float,8> &baseline() const { return noise; }
    // Optional display output is interleaved like Packet::adc, in signed ADC units.
    using Samples=std::array<float,128>;
    Reading push(const Packet &p,Samples *filtered=nullptr) {
        Reading r;
        if(phase==State::Disabled || (seen && !consecutive(seq,us,p))) {
            if(filtered) filtered->fill(0);
            if(phase==State::Disabled) r.event=Event::Unsupported;
            else { r.event=Event::Gap; calibrate(); }
            r.state=phase;
            return r;
        }
        unsigned rails[8]{};
        float change[8]{};
        uint8_t flat=0,clipped=0;
        for(unsigned i=0;i<128;i++) {
            const unsigned c=i%8;
            auto x=p.adc[i];
            if(x==0 || x==65535) ++rails[c];
            still[c]=(seen || i>=8) && x==last[c] ? still[c]+1 : 1;
            if(seen || i>=8) change[c]+=std::abs(int(x)-int(last[c]))/16.f;
            last[c]=x;
            if(still[c]>=128) flat|=1u<<c;
            float v=filters[c].push(x,mains);
            if(filtered) (*filtered)[i]=v;
            r.rms[c]+=v*v;
        }
        for(unsigned c=0;c<8;c++) {
            if(rails[c]>=4) clipped|=1u<<c;
            r.rms[c]=std::sqrt(r.rms[c]/16);
        }
        seq=p.seq; us=p.us; seen=true;
        if(clipped || flat) {
            r.faults=clipped|flat;
            r.event=clipped ? Event::Clipped : Event::Flat;
            calibrate();
        } else r.event=advance(p,r,change);
        r.state=phase;
        return r;
    }
    Event finish() {
        bool incomplete=phase==State::Active || phase==State::Rising;
        calibrate();
        phase=State::Disabled;
        return incomplete ? Event::Incomplete : Event::None;
    }
};
}
