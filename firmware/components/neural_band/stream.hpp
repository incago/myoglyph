#pragma once
#include "datax.hpp"
#include "emg_frame.hpp"
#include "link.hpp"
#include "gesture_mapper/mapping.hpp"
#include <cmath>

namespace bridge::band {
// Application protocol references: Android band-core session.rs, gestures.rs
// and Kinesis BandBatteryStatus.swift. No registration or record-layer keys.
enum Kind : uint32_t {
    Rpc=0x02000315, Rejected=0x0300c001, Emg=0x0200020a,
    Button=0x0200020d, Gyro=0x0200020f, Orientation=0x02000212
};
struct Stamp { uint64_t seq, us; };
struct Listener {
    virtual void gesture(Gesture,Stamp,uint32_t /*arrivalMs*/) {}
    virtual void gyro(std::array<int16_t,3>,Stamp) {}
    virtual void orientation(std::array<float,4>,Stamp) {}
    virtual void emg(const Packet &) {}
    virtual ~Listener()=default;
};
struct Counters {
    uint32_t frames=0, ignored=0, duplicates=0, emgGaps=0;
};
class Stream {
    BandLink &link;
    Listener &listener;
    DataX datax;
    Format format{};
    uint32_t session=0, started=0;
    bool active=false, batteryPending=false, batteryRequested=false, discardInput=false;
    struct Previous { bool set; Stamp stamp; };
    Previous previous[4]{};
    struct Tap { bool seen, derived; uint32_t at; };
    Tap taps[names.size()]{};

    bool fail() {
        close();
        link.block();
        return false;
    }
    bool skip() { ++stats.ignored; return true; }
    bool fresh(unsigned i,Stamp s) {
        auto &prev=previous[i];
        if(prev.set) {
            if(s.seq<=prev.stamp.seq || s.us<prev.stamp.us) {
                ++stats.duplicates;
                return false;
            }
            if(i==3 && s.seq!=prev.stamp.seq+1) ++stats.emgGaps;
        }
        prev={true,s};
        if(discardInput) { ++stats.ignored; return false; }
        return true;
    }
    bool button(const Fields &f,Stamp stamp,uint32_t at) {
        if(f.numbers[12]) return skip();
        auto finger=f.numbers[3], action=f.numbers[4], derived=f.numbers[5];
        Gesture g;
        bool fromDerived=false;
        if(finger==1) {
            fromDerived=derived>=5 && derived<=8;
            switch(fromDerived ? derived+1 : action) {
                case 6: g=Gesture::Up; break;
                case 7: g=Gesture::Down; break;
                case 8: g=Gesture::Left; break;
                case 9: g=Gesture::Right; break;
                default: return skip();
            }
        } else if(finger==2 || finger==3) {
            fromDerived=derived>=1 && derived<=3;
            if(derived==3) g=Gesture::Hold;
            else if((fromDerived ? derived+2 : action)==3) g=finger==2 ? Gesture::Index : Gesture::Middle;
            else if((fromDerived ? derived+2 : action)==4) g=finger==2 ? Gesture::DoubleIndex : Gesture::DoubleMiddle;
            else return skip();
        } else return skip();
        if(!fresh(0,stamp)) return true;
        auto &tap=taps[size_t(g)];
        if(tap.seen && tap.derived!=fromDerived && at-tap.at<180) {
            ++stats.duplicates;
            return true;
        }
        tap={true,fromDerived,at};
        listener.gesture(g,stamp,at);
        return true;
    }
    bool battery(Bytes payload) {
        Fields rpc,wrapper,info;
        if(!batteryPending || !rpc.parse(payload,field(1)|field(2),field(3)) ||
           rpc.numbers[1]!=1) return skip();
        batteryPending=false;
        if(rpc.numbers[2]!=1 || !wrapper.parse(rpc.blobs[3],0,field(1)) ||
           !info.parse(wrapper.blobs[1],field(1)|field(2),0) || !info.has(1) ||
           info.numbers[1]>100 || info.numbers[2]>1) return skip();
        link.battery=int(info.numbers[1]);
        return true;
    }
    bool control(Bytes payload,uint32_t at) {
        Fields rpc,flags;
        if(!rpc.parse(payload,field(1)|field(2),field(5)) || !rpc.has(1)) return false;
        if(rpc.numbers[1]!=3 && rpc.numbers[1]!=5) return skip();
        if(rpc.numbers[2]!=1 || !flags.parse(rpc.blobs[5],field(3)|field(6)|field(8),0) ||
           flags.numbers[3]!=1 || flags.numbers[6]!=1 || flags.numbers[8]!=1) return false;
        if(link.ready()) return true;
        return rpc.numbers[1]==3 && link.subscribed(session,at);
    }
    bool dispatch(uint16_t channel,uint32_t kind,Bytes payload,uint32_t at) {
        ++stats.frames;
        const auto route=channel&0x80ff;
        if(route==5) {
            if(kind==Rejected) return false;
            if(kind==Rpc) return control(payload,at);
            return skip();
        }
        if(!link.ready()) return skip();
        if((route&0xff)==8) {
            if(kind==Rpc) return battery(payload);
            if(kind==Rejected) batteryPending=false;
            return skip();
        }
        if(kind==Emg) {
            if(!format.supported()) return skip();
            Packet p{};
            if(!decodeBatch(format,payload.data,payload.size,p)) return false;
            if(fresh(3,{p.seq,p.us})) listener.emg(p);
            return true;
        }
        if(kind!=Button && kind!=Gyro && kind!=Orientation) return skip();
        Fields f;
        unsigned numeric=field(1)|field(2);
        if(kind==Button) numeric|=field(3)|field(4)|field(5)|field(12);
        if(!f.parse(payload,numeric,kind==Button ? 0 : field(3)) || !f.has(1) || !f.has(2)) return false;
        Stamp stamp{f.numbers[1],f.numbers[2]};
        if(kind==Button) return button(f,stamp,at);
        auto bytes=f.blobs[3];
        if(kind==Gyro) {
            if(bytes.size!=6) return false;
            std::array<int16_t,3> axes{};
            for(unsigned i=0;i<3;i++)
                axes[i]=int16_t(bytes.data[i*2]|(uint16_t(bytes.data[i*2+1])<<8));
            if(fresh(1,stamp)) listener.gyro(axes,stamp);
        } else {
            static_assert(sizeof(float)==4);
            if(bytes.size!=16) return false;
            float norm=0;
            std::array<float,4> q{};
            for(unsigned i=0;i<4;i++) {
                uint32_t word=0;
                for(unsigned j=0;j<4;j++) word|=uint32_t(bytes.data[4*i+j])<<(8*j);
                std::memcpy(&q[i],&word,4);
                norm+=q[i]*q[i];
            }
            if(!std::isfinite(norm) || norm<0.9f || norm>1.1f) return false;
            if(fresh(2,stamp)) listener.orientation(q,stamp);
        }
        return true;
    }
    bool current(uint32_t id) const {
        return active && id==session && id==link.epoch &&
            (link.stage==Stage::Subscribing || link.ready());
    }
public:
    Counters stats;
    Stream(BandLink &b,Listener &l):link(b),listener(l) {}
    // Still validate the frame and advance sequence numbers. Control messages
    // (including a rejection) must take effect across an input reset.
    void discardPartialInput() { discardInput=datax.partial(); }
    void close() {
        active=discardInput=false;
        datax.reset();
    }
    // The authenticated transport sends these requests after link setup.
    // Only supply a Format after a separate raw EMG negotiation.
    Bytes begin(uint32_t id,uint32_t now,Format verified={}) {
        if(id!=link.epoch || link.stage!=Stage::Subscribing || (active && session==id)) return {};
        session=id; started=now; format=verified;
        active=true; batteryPending=batteryRequested=discardInput=false;
        datax.reset();
        stats={};
        for(auto &p:previous) p={};
        for(auto &t:taps) t={};
        static constexpr uint8_t requests[]={
            0x80,12,0x80,5, 0x81,0,0xce,0x56, 2,0,3,0x14, 8,2,34,0,
            0,10,0x80,5, 8,3,34,6,24,1,48,1,64,1
        };
        return {requests,sizeof(requests)};
    }
    // One optional battery query per session.
    Bytes queryBattery(uint32_t id) {
        if(!current(id) || !link.ready() || batteryRequested) return {};
        batteryPending=batteryRequested=true;
        static constexpr uint8_t request[]={0x80,12,0x80,8, 0x81,0,0xce,0x56, 2,0,3,0x14, 8,1,18,0};
        return {request,sizeof(request)};
    }
    bool poll(uint32_t id,uint32_t now) {
        if(!current(id)) return false;
        if(datax.expired(now) || (!link.ready() && now-started>=3000)) {
            close();
            link.lost(now);
            return false;
        }
        return true;
    }
    bool receive(uint32_t id,Bytes bytes,uint32_t now) {
        if(!poll(id,now)) return false;
        bool ok=datax.feed(bytes,now,[&](uint16_t channel,uint32_t kind,Bytes payload,uint32_t at) {
            const bool accepted=current(id) && dispatch(channel,kind,payload,at);
            discardInput=false;
            return accepted;
        });
        return ok || fail();
    }
};
}
