#pragma once
#include "live_profile.hpp"
#include "emg_processor/stroke.hpp"
#include "emg_processor/alignment.hpp"
#include "input_controller/controller.hpp"
#include "neural_band/stream.hpp"

namespace bridge {
// The DataX consumer and pump run on the same task. Transport callbacks must
// hand off before this boundary. Never call the classifier inside receive().
class Handwriting final: public band::Listener {
    Controller &ctl;
    const Engine &model;
    emg::Strokes strokes;
    emg::Alignment position;
    const Habits* habits=nullptr;
    LiveProfile session;
    bool adapt=false,estimatedStart=false;
    static constexpr unsigned capacity=8;
    struct Entry { Packet packet; uint32_t arrived; };
    std::array<Entry,capacity> queue{};
    unsigned head=0,count=0;
    uint32_t epoch=0,arrival=0,interval=0;
    bool live=false;
    uint32_t lastPacket=0;
    // Only a decoded packet from this capture can refresh the clock.
    bool expired(uint32_t now) {
        if(now-lastPacket<250) return false;
        ++stats.silence;
        stop();
        ctl.band.lost(now);
        return true;
    }
    Controller::Capture ticket{};

    void emg(const Packet &p) override {
        if(!active()) return;
        if(count==capacity) {
            ++stats.overflow;
            stop();
            return;
        }
        lastPacket=arrival;
        queue[(head+count)%capacity]={p,arrival};
        ++count;
        stats.highWater=std::max(stats.highWater,count);
    }
public:
    struct Stats { unsigned received=0,classified=0,blocked=0,accepted=0,invalid=0,overflow=0,highWater=0,silence=0; } stats;
    struct Result {
        emg::Event event=emg::Event::None;
        Prediction prediction{};
        unsigned estimatedDelay=0;
        bool added=false,learnedEdge=false,adapted=false;
        emg::Segment segment{};
        float ratio=0;
        emg::Gate gate=emg::Gate::Pass;
    };
    Handwriting(Controller& c,const Engine& m):ctl(c),model(m) {}
    bool active() const {
        return live && ctl.band.ready() && epoch==ctl.band.epoch && interval==ctl.interval() && ctl.armed() &&
               ctl.mode==Mode::Writing && !ctl.pending();
    }
    const LiveProfile& adaptation() const { return session; }
    // Confirmed prompts arrive outside draft capture. Never change the
    // alignment of a stroke already in progress or leave a stale fit active.
    bool recalibrate(const emg::Prompts& first,const emg::Prompts& second) {
        if(!adapt || !active() || count || strokes.capturing()) return false;
        const auto fitted=LiveProfile::calibrate(model,*habits,first,second);
        if(!fitted.ready()) { stop(); return false; }
        position=fitted;
        estimatedStart=false;
        session={};
        strokes.setPace(habits->typicalMs());
        return true;
    }
    void suspend() {
        session={};
        adapt=estimatedStart=false;
        head=count=0;
        live=false;
        position={};
        habits=nullptr;
        strokes.finish();
    }
    void stop() {
        suspend();
        ctl.disable();
    }
    // The caller owns the verified, immutable profile for this session.
    bool begin(Format verified,uint32_t now,const emg::Alignment& fitted,
               emg::Cadence pace=emg::Cadence::Standard,const emg::BoundaryTree* tree=nullptr,
               const Habits* profile=nullptr,bool adaptive=false,bool synthetic=false) {
        session={};
        estimatedStart=false;
        adapt=adaptive && profile;
        ctl.tick(now);
        head=count=0;
        ticket={};
        lastPacket=now;
        epoch=ctl.band.epoch;
        interval=ctl.interval();
        position=fitted;
        habits=profile;
        live=(!profile || model.language()==input::Language::Korean) && position.ready() && model.startStrokes(synthetic) && strokes.begin(verified,60,true,pace,tree,profile?profile->typicalMs():0);
        if(!active()) { stop(); return false; }
        return true;
    }
    // Call before dispatching bytes from this session.
    bool receiving(uint32_t id,uint32_t now) {
        if(!live || id!=epoch) return false;
        ctl.tick(now);
        if(ctl.pending()) { suspend(); return false; }
        if(!active()) { stop(); return false; }
        if(expired(now)) return false;
        arrival=now;
        return true;
    }
    unsigned queued() const { return count; }
    Result pump(uint32_t now) {
        Result result;
        if(!live) return result;
        ctl.tick(now);
        if(ctl.pending()) { suspend(); return result; }
        if(!active()) { stop(); return result; }
        if(expired(now)) { result.event=emg::Event::Gap; return result; }
        if(!count) return result;
        auto &item=queue[head];
        head=(head+1)%capacity;
        --count;
        ++stats.received;
        if(now-item.arrived>100) {
            ++stats.invalid;
            stop();
            result.event=emg::Event::Gap;
            return result;
        }
        Features x{};
        auto r=strokes.push(item.packet,x);
        result.event=r.event;
        result.segment=r.segment;
        result.ratio=r.ratio;
        switch(r.event) {
            case emg::Event::Start: ticket=ctl.beginCapture(epoch,now,model.language()); break;
            case emg::Event::Complete: {
                // A language change retires the stroke before inference, so
                // stale activity cannot affect personalization or rollback.
                if(!ctl.currentCapture(ticket)) {
                    ++stats.blocked;
                    if(adapt) session.interrupt();
                    break;
                }
                result.estimatedDelay=strokes.estimatedDelay();
                result.learnedEdge=strokes.learnedEdge();
                Features corrected{};
                const auto ms=unsigned((r.segment.endUs-r.segment.startUs+500)/1000);
                result.gate=position.apply(x,corrected);
                if(result.gate==emg::Gate::Pass) {
                    ++stats.classified;
                    auto& p=result.prediction;
                    if(!model.recognize(corrected,p)) {
                        ++stats.invalid;
                        p={};
                        stop(); // retire capture, draft, adaptation and queued reports
                        return result;
                    }
                    if(habits && habits->choose(p,corrected,
                        session.normalized(ms))!=p.id &&
                       model.permitsRunner(p.runner,corrected)) {
                        std::swap(p.id,p.runner);
                        p.gap=p.margin=0; // original scores do not rank the revised pair
                        result.adapted=true;
                    }
                } else ++stats.blocked;
                // A rejected motion retires the capture without editing the draft.
                result.added=ctl.review(ticket,model.language(),result.prediction.id,item.arrived,now);
                if(adapt) {
                    if(!result.added || result.adapted || estimatedStart || result.estimatedDelay)
                        session.interrupt();
                    else if(session.observe(*habits,result.prediction,corrected,ms))
                        strokes.setPace(session.typical(habits->typicalMs()));
                    estimatedStart=result.estimatedDelay!=0;
                }
                if(result.added) ++stats.accepted;
                else ++stats.invalid;
                break;
            }
            case emg::Event::None:
            case emg::Event::Ready: break;
            default:
                ++stats.invalid;
                // A fault must not silently splice the surrounding jamo.
                stop();
        }
        return result;
    }
};
}
