#pragma once
#include "gesture_mapper/mapping.hpp"
#include "hangul_input/composer.hpp"
#include "neural_band/link.hpp"
namespace bridge {
enum class Mode : uint8_t { Standby, Gesture, Writing, Training, Debug, KeyTest };
inline constexpr const char *modes[]={"Standby","Gesture","Writing","Training","Debug","Key test"};
struct Sink {
    virtual bool send(const Report&) = 0;
    virtual ~Sink() = default;
};
class Controller {
    Sink &out;
    bool armed_=false, seen=false;
    uint8_t subscriptions=0;
#ifdef MYOGLYPH_BASE
    static constexpr std::u32string_view testKeys=U"123456";
#else
    static constexpr std::u32string_view testKeys=U"ㅎㅏㄴㄱㅡㄹ";
#endif
    unsigned testSteps_=0;
    uint32_t last=0, enabledAt=0, armedEpoch=0;
    hangul::Draft draft_;
    input::Editor editor;
    input::Language layout=input::Language::Unknown,waiting=input::Language::Unknown;
    input::Switch method=input::Switch::Manual;
    hangul::Text queue;
    size_t cursor=0;
    static constexpr uint32_t spacingMs=30;
    uint32_t nextKey=0;
    uint32_t recognition=0, armInterval=0;
    bool capturing=false;
    input::Language captureLanguage=input::Language::Unknown;
    void invalidateCapture() { capturing=false; ++recognition; }
    bool writing(uint32_t epoch,uint32_t now) {
        tick(now);
        return armed_ && mode==Mode::Writing && keyboard() && band.epoch==epoch;
    }
    bool emit(Report r) {
        if (!r.id || !armed_ || !(subscriptions & (1u << (r.id-1)))) return false;
        const bool pressed=out.send(r);
        const bool released=out.send(r.release());
        if (!pressed || !released) { ++errors; disable(); return false; }
        ++sent; return true;
    }
public:
    explicit Controller(Sink &sink) : out(sink) {}
    BandLink band;
    Mapping mapping;
    Mode mode=Mode::Standby;
    unsigned sent=0, errors=0, stalls=0;
    uint32_t interval() const { return armInterval; }
    bool armed() const { return armed_; }
    bool keyboard() const { return subscriptions&1; }
    const hangul::Draft &draft() const { return draft_; }
    input::Selection selection() const { return editor.selection; }
    input::Language requested() const { return waiting; }
    input::Language hostLanguage() const { return layout; }
    bool selectLanguage(input::Selection choice,uint32_t epoch,uint32_t now) {
#ifdef MYOGLYPH_BASE
        if(choice!=input::Selection::English) return false;
#endif
        if(choice>input::Selection::EnglishWord || !writing(epoch,now) || pending()) return false;
        invalidateCapture();
        editor.selection=choice;
        return true;
    }
    size_t pending() const { return queue.size-cursor; }
    void cancel() {
        if(capturing) invalidateCapture();
        if(draft_.size()) draft_.clear();
        if(queue.size) queue={};
        cursor=0;
        layout=waiting=input::Language::Unknown;
        editor={};
    }
    void disable() { armed_=false; seen=false; testSteps_=0; cancel(); }
    // Consume the stop press before B can change modes or select an action.
    bool stopIfArmed() {
        if(!armed_) return false;
        disable();
        return true;
    }
    void setMode(Mode next) { disable(); mode=next; }
    void host(uint8_t encryptedSubscriptions) {
        if (subscriptions != encryptedSubscriptions) disable();
        subscriptions=encryptedSubscriptions;
    }
    bool arm(uint32_t now) {
        disable();
        if (mode==Mode::Writing && !keyboard()) return false;
        if (mode==Mode::KeyTest ? !keyboard() :
            (!band.ready() || !subscriptions || (mode!=Mode::Gesture && mode!=Mode::Writing))) return false;
        ++armInterval; enabledAt=now; armedEpoch=band.epoch; armed_=true; return true;
    }
    // A delayed main loop must not resume an old, partially sent sentence.
    void tick(uint32_t now) {
        if(pending() && !input::supported(waiting) && int32_t(now-nextKey)>200) {
            ++stalls;
            disable();
        }
        if ((mode!=Mode::KeyTest && (!band.ready() || armedEpoch!=band.epoch)) ||
            (armed_ && now-enabledAt>=30000u)) disable();
        band.tick(now);
    }
    bool event(uint32_t epoch, size_t gesture, uint32_t captured, uint32_t now) {
        tick(now);
        if (!armed_ || (mode!=Mode::Gesture && mode!=Mode::Writing) || epoch!=band.epoch || now-captured>200 ||
            int32_t(captured-enabledAt)<0 || (seen && int32_t(captured-last)<100)) return false;
        if(mode==Mode::Writing) {
            auto action=mapping.get(gesture).name;
            if((action!="language" && action!="lang1") || pending()) return false;
            seen=true; last=captured;
            return selectLanguage(editor.language()!=input::Language::English?
                input::Selection::English:input::Selection::Korean,epoch,now);
        }
        seen=true; last=captured;
        return emit(mapping.get(gesture).report);
    }
    bool write(char32_t c, uint32_t epoch, uint32_t now, bool confirmed) {
        if(capturing) invalidateCapture();
        if (editor.language()!=input::Language::Korean || !writing(epoch,now) || !confirmed || pending() || draft_.size()) return false;
        auto seq=encode(c);
        return emit(seq.first) && (!seq.second.id || emit(seq.second));
    }
    // Bind one asynchronous result to the active draft and arm interval.
    // A prediction can only edit a draft. Emission requires a separate confirm.
    struct Capture { uint32_t token,epoch,at; };
    Capture beginCapture(uint32_t epoch,uint32_t now,input::Language source) {
        invalidateCapture();
        captureLanguage=source;
        capturing=writing(epoch,now) && !pending() && input::supported(source) && editor.language()==source;
        return {recognition,epoch,now};
    }
    bool currentCapture(Capture request) const {
        return capturing && request.token==recognition && request.epoch==band.epoch &&
               captureLanguage==editor.language();
    }
    bool review(Capture request,input::Language modelLanguage,int id,uint32_t finished,uint32_t now) {
        if(!currentCapture(request)) return false;
        invalidateCapture();
        // Class IDs overlap. Never interpret a result in another vocabulary.
        if(modelLanguage!=captureLanguage) return false;
        const auto labels=input::alphabet(captureLanguage);
        if(id<0 || size_t(id)>=labels.size() || now-finished>200 || finished-request.at>2000) return false;
        return edit(labels[id],request.epoch,now);
    }
    bool edit(char32_t c,uint32_t epoch,uint32_t now) {
        if(capturing) invalidateCapture();
        if(!writing(epoch,now) || pending() || !editor.accepts(c) || !draft_.mixed(c)) return false;
        editor.accepted(c);
        return true;
    }
    bool eraseGlyph(uint32_t epoch,uint32_t now) {
        if(capturing) invalidateCapture();
        return writing(epoch,now) && !pending() && draft_.erase(true);
    }
    // Replace only the reviewed draft. Validate in a temporary buffer so
    // failed imports never consume a prefix or enqueue any keyboard reports.
    bool replaceDraft(std::u32string_view before,std::u32string_view after,
                      uint32_t interval,uint32_t epoch,uint32_t now) {
        if(!writing(epoch,now) || armInterval!=interval || pending() || capturing ||
           before!=draft_.preview().view() || after.empty() || after.size()>hangul::Text::limit) return false;
        for(auto c:before) if(input::latin(c)) return false;
        hangul::Draft next;
        for(auto c:after) if(!next.input(c)) return false;
        if(next.preview().view()!=after) return false;
        draft_=next;
        return true;
    }
    // Existing Korean-only callers cannot accidentally send a mixed draft.
    bool confirm(uint32_t epoch,uint32_t now) {
        const auto text=draft_.preview();
        for(auto c:text.view()) if(input::latin(c)) return false;
        return confirmMixed(epoch,now,input::Language::Korean,input::Switch::Manual);
    }
    bool confirmMixed(uint32_t epoch,uint32_t now,input::Language host,input::Switch strategy) {
        if(capturing) invalidateCapture();
        if(!writing(epoch,now) || pending() || !input::supported(host) ||
           strategy>input::Switch::Lang1 || !draft_.plan(queue)) return false;
        auto state=host;
        unsigned extra=0;
        for(auto c:queue.view()) {
            auto target=input::required(c);
            if(!input::stroke(c).id) { queue={}; return false; }
            if(input::supported(target) && state!=target) { state=target; ++extra; }
        }
        if(now-enabledAt+(queue.size-1+extra)*spacingMs>=30000u) { queue={}; return false; }
        layout=host;
        method=strategy;
        nextKey=now;
        return true;
    }
    // A shortcut is only a request. A human or the virtual host must
    // independently verify the destination before the next character.
    bool acknowledge(input::Language observed,uint32_t epoch,uint32_t now) {
        if(!writing(epoch,now) || !input::supported(waiting) || observed!=waiting ||
           int32_t(now-nextKey)<0) return false;
        if(now-enabledAt+(pending()-1)*spacingMs>=30000u) { disable(); return false; }
        layout=observed;
        waiting=input::Language::Unknown;
        nextKey=now;
        return true;
    }
    bool sendNext(uint32_t now) {
        if(!pending() || !writing(armedEpoch,now) || input::supported(waiting) ||
           int32_t(now-nextKey)<0) return false;
        const auto c=queue.data[cursor];
        const auto target=input::required(c);
        nextKey=now+spacingMs;
        if(input::supported(target) && layout!=target) {
            waiting=target;
            layout=input::Language::Unknown;
            if(method==input::Switch::Manual) return false;
            return emit(method==input::Switch::Lang1?key(0x90):key(44,1));
        }
        if(!emit(input::stroke(c))) { disable(); return false; }
        if(++cursor==queue.size) {
            auto previous=selection();
            cancel();
            if(previous==input::Selection::English) editor.selection=previous;
        }
        return true;
    }
    bool testAction(size_t action, uint32_t now) {
        tick(now);
        if (mode!=Mode::KeyTest || action>=std::size(actions)) return false;
        auto ok=emit(actions[action].report);
        disable();
        return ok;
    }
    unsigned testSteps() const { return testSteps_; }
    bool nextTestKey(uint32_t now) {
        tick(now);
        if(mode!=Mode::KeyTest || !armed_ || testSteps_>=testKeys.size()) return false;
        if(!emit(input::stroke(testKeys[testSteps_]))) return false;
        const unsigned completed=testSteps_+1;
        if(completed==testKeys.size()) disable();
        testSteps_=completed; // Show 6/6 after locking. arm() always starts at zero.
        return true;
    }
};
}
