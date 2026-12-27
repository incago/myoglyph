#pragma once
#include "latin.hpp"
#include <type_traits>

namespace bridge::models {
enum class Outcome { Normal, Recovered, Fault };

// One instance per source and segmentation type. All operations run on
// the consumer task. Storage is touched at session start and recovery only.
template<class Store,class Decoder=Portable>
class Personal final:public Engine {
    using Bank=BankFor<Decoder>;
    static constexpr bool english=std::is_same_v<Decoder,Latin>;
    Store& store;
    const unsigned mode;
    mutable Bank current,prior;
    mutable bool ready=false,backup=false;
    mutable uint32_t evidence[3]{};
    mutable unsigned count=0;

    static uint32_t digest(const Bank& b) { return crc(b.payload(),b.length); }
    bool recover() const {
        ready=false;
        auto slot=current.active;
        auto version=current.generation, older=prior.generation;
        auto hash=digest(current), oldHash=digest(prior);
        store.select(mode);
        // A replacement, read fault or newly damaged peer invalidates the decision.
        if(!current.restore(store,FormatCheck{}) || current.ioError || current.active!=slot ||
           current.generation!=version || digest(current)!=hash ||
           !prior.restore(store,FormatCheck{},slot) || prior.ioError ||
           prior.generation!=older || digest(prior)!=oldHash) return false;
        if(!current.quarantine(store) || !current.restore(store,FormatCheck{}) ||
           current.ioError || current.quarantined!=(1u<<slot) ||
           current.active!=prior.active || current.generation!=older || digest(current)!=oldHash)
            return false;
        backup=false;
        count=0;
        return true; // keep stopped until a fresh capture is explicitly started
    }
public:
    Personal(Store& s,unsigned area):store(s),mode(area),
        current(area>=2,area%2),prior(area>=2,area%2) {}
    input::Language language() const override {
        return english?input::Language::English:input::Language::Korean;
    }
    bool writerMatches(const uint8_t* tag) const {
        return english && ready && !std::memcmp(current.payload()+12,tag,8);
    }
    bool start() const {
        count=0;
        ready=backup=false;
        if(english?(mode<4 || mode>5):mode>3) return false;
        store.select(mode);
        if(!current.restore(store,FormatCheck{}) || current.ioError) return false;
        backup=prior.restore(store,FormatCheck{},current.active);
        if(prior.ioError) return false;
        if(backup) {
            if constexpr(english)
                backup=current.model.sameLabels(prior.model) &&
                       !std::memcmp(current.payload()+12,prior.payload()+12,32);
            else
                backup=current.payload()[7]==prior.payload()[7] &&
                       !std::memcmp(current.payload()+8,prior.payload()+8,current.payload()[7]);
        }
        ready=true;
        return true;
    }
    bool startStrokes(bool mock) const override { return mode>=2 && mock==bool(mode%2) && start(); }
    Prediction predict(const Features& x) const override {
        return ready?current.model.predict(x,mode%2):Prediction{};
    }
    bool permitsRunner(int id,const Features& x) const override {
        return ready && current.model.permitsRunner(id,x);
    }
    unsigned strikes() const { return count; }
    int slot() const { return current.active; }
    Outcome evaluate(const Features& x,int expected,Prediction& result) const {
        result={};
        if(!ready || expected < -1 || expected>=(english?46:24)) return Outcome::Fault;
        result=predict(x);
        // Only total activation loss counts without confirmed labels.
        // Never infer a wrong accepted label from another model's opinion.
        bool error=expected>=0 ? result.id!=expected : result.inactive;
        // A different label vocabulary is not evidence of regression.
        if(error && backup) {
            auto other=prior.model.predict(x,mode%2);
            if(expected>=0 ? other.id==expected : other.id>=0 && other.gap>=20) {
                const auto fingerprint=crc(reinterpret_cast<const uint8_t*>(x.data()),x.size());
                for(unsigned i=0;i<count;i++) if(evidence[i]==fingerprint) return Outcome::Normal;
                evidence[count++]=fingerprint;
                if(count==3) {
                    result={};
                    return recover()?Outcome::Recovered:Outcome::Fault;
                }
                return Outcome::Normal;
            }
        }
        count=0;
        return Outcome::Normal;
    }
    bool recognize(const Features& x,Prediction& p) const override {
        return evaluate(x,-1,p)==Outcome::Normal;
    }
};
}
