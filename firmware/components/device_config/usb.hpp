#pragma once
#include "inference_engine/personal.hpp"
#include "power_manager/policy.hpp"
#include <variant>

namespace bridge::usb {
using models::get32;
using models::put32;
using models::crc;
enum Op { Info=1, Set, Begin, Data, Commit, Evaluate };
enum Result { Ok, Locked, Invalid, Sequence, Storage, Corrupt };

inline bool valid(unsigned level,unsigned seconds) {
    return level>=25 && level<=120 && seconds>=15 && seconds<=120;
}

struct Permission {
    bool open=false;
    uint32_t start=0;
    void update(uint32_t now,bool connected,bool safe,bool toggle) {
        if(!connected || !safe || now-start>=60000) open=false;
        if(connected && safe && toggle) { open=!open; start=now; }
    }
};

// The same state machine runs on the Stick and the Mac simulator.
// Each request has an id, opcode and payload. Only one upload can be pending.
template<class Store>
class Link {
    using Korean= models::Personal<Store>;
    using English= models::Personal<Store,Latin>;
    using EnglishBank=models::BankFor<Latin>;
    std::variant<std::monostate,Korean,English> engine;
    void clearEngine() { engine.template emplace<0>(); }
    unsigned nextSample=0,area=0;
    uint32_t nextId=0;
    std::variant<std::monostate,models::Bank,EnglishBank> bank;
    uint8_t model[Portable::limit];
    uint32_t token=0, expected=0, last=0, first=0, progress=0;
    unsigned size=0, received=0, kind=0;
    char line[192], reply[100]{};
    unsigned used=0;
    uint8_t previous[96];
    unsigned cached=0;
    bool writable=false;
    static int digit(char c) {
        if(c>='0' && c<='9') return c-'0';
        if(c>='a' && c<='f') return c-'a'+10;
        return -1;
    }
    template<class Slots>
    Result info(Store& store,Backlight& light,unsigned mode,uint8_t* out,unsigned& count) {
        store.select(mode);
        auto& selected=bank.template emplace<Slots>(mode>=2,mode%2);
        selected.restore(store,models::FormatCheck{});
        if(selected.ioError) return Storage;
        out[0]=light.level; out[1]=light.seconds; out[2]=writable;
        out[3]=uint8_t(selected.active+1); out[4]=selected.damaged;
        put32(out+5,selected.generation);
        put32(out+9,selected.length);
        put32(out+13,crc(selected.payload(),selected.length));
        put32(out+17,store.available());
        count=21;
        return Ok;
    }
    template<class Classifier>
    Result evaluate(Store& store,const uint8_t* p,uint8_t* out,unsigned& count) {
        if(size) return Sequence;
        Features features{};
        std::memcpy(features.data(),p+8,features.size());
        if(*std::max_element(features.begin(),features.end())!=127 ||
           *std::min_element(features.begin(),features.end())<0) return Invalid;
        if(!p[6]) {
            area=p[5];
            nextSample=0;
            auto& active=engine.template emplace<Classifier>(store,area);
            if(!active.start()) { clearEngine(); return Storage; }
        } else if(!std::holds_alternative<Classifier>(engine) || area!=p[5] || nextSample!=p[6] || nextId!=get32(p)) return Sequence;
        auto* active=std::get_if<Classifier>(&engine);
        if(area>=4 && !active->writerMatches(p+72)) { clearEngine(); return Invalid; }
        Prediction result;
        auto state=active->evaluate(features,p[7],result);
        if(state==models::Outcome::Fault) { clearEngine(); return Storage; }
        out[0]=uint8_t(result.id+1);
        out[1]=uint8_t(active->strikes());
        out[2]=state==models::Outcome::Recovered;
        out[3]=uint8_t(active->slot()+1);
        count=4;
        ++nextSample;
        nextId=get32(p)+1;
        if(out[2]) clearEngine();
        return Ok;
    }
    Result execute(Store& store,Backlight& light,const uint8_t* p,unsigned n,uint8_t* out,unsigned& count) {
        const auto op=p[4];
        if(op==Info && n==6 && p[5]<6)
            return p[5]>=4?info<EnglishBank>(store,light,p[5],out,count):info<models::Bank>(store,light,p[5],out,count);
        if(!writable) return Locked;
        if(op==Evaluate && n>=8 && p[6]<64) {
            if(n==72 && p[5]<4 && p[7]<24) return evaluate<Korean>(store,p,out,count);
            if(n==80 && p[5]>=4 && p[5]<6 && p[7]<46) return evaluate<English>(store,p,out,count);
            return Invalid;
        }
        clearEngine();
        if(op==Set && n==7 && valid(p[5],p[6])) {
            if(!store.save(p[5],p[6])) return Storage;
            light.level=p[5]; light.seconds=p[6];
            return Ok;
        }
        if(op==Begin && n==14 && p[5]<6 && get32(p+6)>=8 && get32(p+6)<=sizeof(model)) {
            token=get32(p); kind=p[5]; size=get32(p+6); expected=get32(p+10);
            received=0;
            return Ok;
        }
        if(op!=Data && op!=Commit) return Invalid;
        if(!size || n<9 || get32(p+5)!=token) return Sequence;
        if(op==Data) {
            if(n<=13 || n>77 || get32(p+9)!=received || n-13>size-received) return Sequence;
            std::memcpy(model+received,p+13,n-13);
            received+=n-13;
            put32(out,received); count=4;
            return Ok;
        }
        if(n!=9 || received!=size) return Sequence;
        size=0;
        if(crc(model,received)!=expected) return Corrupt;
        store.select(kind);
        auto state=kind>=4?
            bank.template emplace<EnglishBank>(true,kind%2).install(store,model,received,models::FormatCheck{}):
            bank.template emplace<models::Bank>(kind>=2,kind%2).install(store,model,received,models::FormatCheck{});
        if(state==models::Update::Invalid) return Invalid;
        return state==models::Update::StorageError?Storage:Ok;
    }
public:
    void tick(uint32_t now,bool connected,bool allowed) {
        if(!connected || writable!=allowed) {
            used=cached=size=0;
            clearEngine();
        }
        if(now-last>=4000) { cached=0; clearEngine(); }
        if(now-progress>=4000) size=0;
        if(now-first>=4000) used=0;
        writable=connected && allowed;
    }
    const char* feed(char c,uint32_t now,Store& store,Backlight& light) {
        if(!used) first=now;
        if(c!='\n') {
            if(used<sizeof(line)) line[used++]=c;
            return nullptr;
        }
        unsigned len=used;
        used=0;
        if(len>=sizeof(line) || len<23 || std::memcmp(line,"G5U1 ",5)) return nullptr;
        if(line[len-1]=='\r') --len;
        if(len<23 || (len-5)%2) return nullptr;
        uint8_t req[96],res[32]{};
        unsigned n=(len-5)/2-4;
        for(unsigned i=0;i<n+4;i++) {
            int a=digit(line[5+2*i]),b=digit(line[6+2*i]);
            if(a<0 || b<0) return nullptr;
            req[i]=uint8_t(a*16+b);
        }
        if(crc(req,n)!=get32(req+n)) return nullptr;
        last=now;
        if(n==cached && !std::memcmp(req,previous,n)) return reply;
        std::memcpy(previous,req,n); cached=n;
        put32(res,get32(req));
        unsigned count=0;
        res[4]=execute(store,light,req,n,res+5,count);
        if(res[4]==Ok && (req[4]==Begin || req[4]==Data)) progress=now;
        put32(res+5+count,crc(res,count+5));
        std::memcpy(reply,"G5R1 ",5);
        constexpr char hex[]="0123456789abcdef";
        for(unsigned i=0;i<count+9;i++) {
            reply[5+2*i]=hex[res[i]>>4];
            reply[6+2*i]=hex[res[i]&15];
        }
        reply[5+2*(count+9)]=0;
        return reply;
    }
};
}
