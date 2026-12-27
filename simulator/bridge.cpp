// Browser-only adapter. The only external output is a bounded array of HID bytes.
#include "../tools/simulator/ble_load.hpp"
#include "power_manager/policy.hpp"
#include "diagnostics/english_check.hpp"
#include "weights.hpp"
#include "../tools/simulator/continuous.hpp"
#include "../tools/simulator/wear.hpp"
#include "../tools/simulator/model_slots.hpp"
#include "hangul_input/correction.hpp"
#include <new>
#include "diagnostics/live_check.hpp"
using namespace bridge;
static_assert(trained.synthetic, "Never package a personal model into the simulator");

namespace {
struct Trace final: Sink {
    Report reports[4]{};
    unsigned size=0;
    bool fail=false;
    bool send(const Report &r) override {
        if(fail || size>=4) return false;
        reports[size++]=r;
        return true;
    }
};
namespace corr=hangul::correction;
struct Review {
    corr::Corrector engine;
    hangul::Text source;
    char32_t buffer[hangul::Text::limit+1]{};
    uint32_t interval=0,epoch=0;
    bool fromDraft=false,valid=false;
} proof;
corr::Hint hints[hangul::Text::limit];
unsigned hintCount=0;
Trace trace;
Controller ctl(trace);
VirtualBand mock(ctl);
Backlight light;
uint32_t now, enabledAt;
unsigned selected, step, trial, failures;
Mapping saved;
const Cnn model(trained);
Portable personal;
models::Memory slots;
models::Bank bank(false,true);
int source=-1;
void forgetSlots() {
    slots={};
    bank=models::Bank(false,true);
    source=-1;
}
uint8_t modelBytes[Portable::limit];
bool enable() {
    enabledAt=now;
    step=0;
    return ctl.arm(now);
}
}
#define API(name) extern "C" __attribute__((export_name(#name))) int name
static demo::Continuous lab;
static PortableHabits profile;
static float strokeRow[76];
static uint8_t upload[PortableHabits::size+32];
API(clearHabits)() {
    std::fill_n(strokeRow,76,0.f);
    lab.model.last={};
    lab.writer.stop();
    lab.ctl.cancel();
    proof.valid=false;
    hintCount=0;
    profile={};
    std::fill_n(upload,sizeof(upload),0);
    return 1;
}
API(demoProfile)() { return int(uintptr_t(check::habit::packed)); }
API(habitBuffer)() { return int(uintptr_t(upload)); }
API(loadHabits)(unsigned size,unsigned demo) {
    using namespace check::habit;
    std::fill_n(strokeRow,76,0.f);
    lab.model.last={};
    lab.writer.stop();
    lab.ctl.cancel();
    proof.valid=false;
    hintCount=0;
    bool ok=profile.load(demo?packed:upload,size,modelID,demo?demoWriter:upload+PortableHabits::size,true);
    std::fill_n(upload,sizeof(upload),0);
    return ok?int(profile.count):0;
}
API(liveTrial)(int shift,unsigned percent,unsigned inconsistent) {
    static check::habit::Trial result;
    if(!profile.count || shift < -16 || shift>16 || percent<65 || percent>160) return 0;
    auto fit=check::habit::refit(profile.value,shift,inconsistent?shift+8:shift);
    if(!fit.ready()) return 0;
    result=check::habit::replay(profile.value,fit,shift,percent);
    return int(uintptr_t(&result));
}
API(habitScores)() {
    static check::habit::Scores scores;
    if(!profile.count) return 0;
    scores=check::habit::compare(profile.value);
    return int(uintptr_t(&scores));
}
API(reset)() {
    clearHabits();
    proof={};
    forgetSlots();
    personal=Portable{};
    std::fill_n(modelBytes,Portable::limit,0);
    mock.~VirtualBand();
    ctl.~Controller();
    new(&ctl) Controller(trace);
    new(&mock) VirtualBand(ctl);
    trace.size=0;
    trace.fail=false;
    saved=Mapping{};
    light={};
    now=selected=step=trial=failures=0;
    mock.connect(now);
    ctl.host(7);
    ctl.setMode(Mode::Writing);
    return 1;
}
API(tick)(uint32_t ms, int wake) {
    now=ms;
    ctl.tick(now);
    if(ctl.band.stage==Stage::Scanning) {
        if(failures) { --failures; ctl.band.lost(now); }
        else mock.connect(now);
    }
    return light.update(now,wake,ctl.armed());
}
API(state)(int field) {
    switch(field) {
        case 0:return int(ctl.mode);
        case 1:return ctl.armed();
        case 2:return ctl.keyboard();
        case 3:return int(ctl.band.stage);
        case 4:return ctl.sent;
        case 5:return ctl.errors;
        case 6:return ctl.armed()?30000-(now-enabledAt):0;
        case 7:return selected;
        case 8:return step;
        case 9:return trial;
        case 10:return light.asleep;
        case 11:return ctl.band.epoch;
        case 12:return mock.stream.stats.frames;
        case 13:return mock.stream.stats.emgGaps;
        case 14:return ctl.draft().size();
        case 15:return ctl.pending();
        case 16:return ctl.draft().boundary();
        case 17:return hangul::Text::limit;
        case 18:return ctl.band.attempts;
        case 19:return ctl.band.stage==Stage::Retry?int(ctl.band.deadline-now):0;
        case 20:return ctl.stalls;
        default:return -1;
    }
}
API(mode)(unsigned m) {
    if(m>=std::size(modes)) return 0;
    ctl.setMode(Mode(m)); trial=step=0; return 1;
}
API(arm)(int on) {
    if(!on) { ctl.disable(); return 1; }
    return enable();
}
API(link)(int phone, int on) {
    ctl.disable();
    if(phone) ctl.host(on?7:0);
    else {
        failures=0;
        ctl.band.stop();
        if(on) mock.connect(now);
    }
    return 1;
}
API(rejectSubscription)() { return !mock.connect(now,false); }
API(drop)(unsigned misses) {
    if(!ctl.band.ready() || misses>BandLink::maxRetries) return 0;
    failures=misses;
    ctl.disable(); ctl.band.lost(now); return 1;
}
API(mapping)(unsigned i, unsigned a) {
    if(i>=names.size()) return -1;
    if(a<std::size(actions)) ctl.mapping.ids[i]=a;
    return ctl.mapping.ids[i];
}
API(actionName)(unsigned i) {
    return i<std::size(actions)?int(uintptr_t(actions[i].name.data())):0;
}
API(gesture)(unsigned i, unsigned age) {
    return mock.input(i,now,age);
}
API(writeKey)(unsigned cp) {
    return ctl.write(cp,ctl.band.epoch,now,true);
}
API(edit)(unsigned cp) { return ctl.edit(cp,ctl.band.epoch,now); }
API(eraseGlyph)() { return ctl.eraseGlyph(ctl.band.epoch,now); }
API(cancelDraft)() { ctl.cancel(); return 1; }
API(languageMode)() { return int(ctl.selection()); }
API(chooseLanguage)(unsigned value) {
    return value<=2 && ctl.selectLanguage(input::Selection(value),ctl.band.epoch,now);
}
API(confirmMixed)(unsigned host,unsigned strategy) {
    return host<=2 && strategy<=2 &&
           ctl.confirmMixed(ctl.band.epoch,now,input::Language(host),input::Switch(strategy));
}
API(waitingFor)() { return int(ctl.requested()); }
API(observeLayout)(unsigned observed) {
    return observed<=2 && ctl.acknowledge(input::Language(observed),ctl.band.epoch,now);
}
API(confirmDraft)() { return ctl.confirm(ctl.band.epoch,now); }
API(advance)() { return ctl.sendNext(now); }
API(preview)() {
    static char32_t buffer[hangul::Text::limit+1];
    const auto text=ctl.draft().preview();
    for(size_t i=0;i<text.size;i++) buffer[i]=text.data[i];
    buffer[text.size]=0;
    return int(uintptr_t(buffer));
}
API(failNext)(int on) { trace.fail=on; return 1; }
API(reports)() { return trace.size; }
API(consume)() { trace.size=0; return int(uintptr_t(trace.reports)); }
static_assert(sizeof(Report)==10);
API(button)(int side,int held) {
    if(side && ctl.armed()) return arm(0);
    if(side && !held) return mode((unsigned(ctl.mode)+1)%std::size(modes));
    if(ctl.mode==Mode::Standby && held) return link(!side,1);
    if(ctl.mode==Mode::KeyTest) {
        if(side) { trial=(trial+1)%std::size(actions); return 1; }
        if(held) return arm(!ctl.armed());
        if(trial) return ctl.testAction(trial,now);
        if(!ctl.armed() || step>=6 || !ctl.testKey(U"ㅎㅏㄴㄱㅡㄹ"[step],now)) return 0;
        if(++step==6) ctl.disable();
        return 1;
    }
    if(ctl.mode==Mode::Gesture) {
        if(side) saved=ctl.mapping;
        else if(held) {
            auto &a=ctl.mapping.ids[selected];
            a=(a+1)%std::size(actions);
        } else selected=(selected+1)%names.size();
        return 1;
    }
    return 0;
}
API(restoreMapping)() { ctl.mapping=saved; return 1; }
// A raw 0.5 s window is copied as interleaved ADC values. A gap is injected
// before preprocessing, so the actual firmware continuity check rejects it.
static uint16_t adc[64*128];
API(englishStroke)(unsigned id,unsigned seed,int drop) {
    static check::EnglishTrial trial;
    static const bool loaded=trial.load();
    std::fill_n(adc,64*128,uint16_t(32768));
    return loaded?trial.run(id,seed,drop!=0,adc):-1;
}
API(samples)() { return int(uintptr_t(adc)); }
// Isolated local replay. No writes to the virtual radio, controller or HID path.
API(modelCapacity)() { return Portable::limit; }
API(modelBuffer)() { return int(uintptr_t(modelBytes)); }
API(loadModel)(unsigned size) {
    bool valid=personal.load(modelBytes,size);
    std::fill_n(modelBytes,Portable::limit,0);
    return valid;
}
// Only for local G5M replay. No persistence across a page reset.
API(bankState)(unsigned field) {
    switch(field) {
        case 0:return bank.active;
        case 1:return bank.generation;
        case 2:return bank.damaged;
        case 3:return bank.active<0?-1:bank.payload()[4];
        case 4:return bank.active<0?-1:source;
        default:return -1;
    }
}
static void useSelected() {
    personal=bank.model;
    ctl.disable();
    hintCount=0;
    proof.valid=false;
}
API(bankInstall)(unsigned n,unsigned interrupt) {
    int result=0;
    if(n>=8 && n<=Portable::limit && modelBytes[5]<=1 &&
       (source<0 || modelBytes[5]==source)) {
        if(source<0) bank=models::Bank(false,modelBytes[5]!=0);
        slots.cutoff=interrupt?n/2:models::capacity;
        const auto update=bank.install(slots,modelBytes,n,models::FormatCheck{});
        slots.cutoff=models::capacity;
        if(bank.active>=0) source=bank.payload()[5];
        if(update==models::Update::Installed) result=1;
        else if(update==models::Update::Unchanged) result=2;
        else if(update==models::Update::StorageError) result=-1;
        if(result) useSelected();
    }
    std::fill_n(modelBytes,Portable::limit,0);
    return result;
}
API(bankRestart)(unsigned damage) {
    if(damage && bank.active>=0) slots.slots[bank.active].bytes[8]^=1;
    bank=models::Bank(false,source==1);
    const bool ok=bank.restore(slots,models::FormatCheck{});
    useSelected();
    return ok;
}
API(bankClear)() {
    forgetSlots();
    personal=Portable{};
    std::fill_n(modelBytes,Portable::limit,0);
    return 1;
}
API(replayModel)(int synthetic) {
    Window window;
    window.start({2048,8,16,16,0});
    for(unsigned i=0;i<64;i++) {
        Packet packet{i,i*7812,{}};
        std::copy_n(adc+i*128,128,packet.adc.begin());
        if(!window.push(packet)) return -1;
    }
    Features x;
    return window.finish(x)?personal.predict(x,synthetic!=0).id:-1;
}
API(infer)(int missing) {
    Features f;
    return mock.samples(adc,missing,now,f)?model.predict(f).id:-1;
}

// Independent, synthetic four-second scope. Each row is the min/max envelope
// across all eight channels for one packet, plus detector state and event data.
API(experiment)(unsigned mode,unsigned notch,unsigned interference) {
    static float rows[fixture::packets][11];
    emg::Activity activity;
    if(mode>unsigned(fixture::Pattern::Sustained) ||
       (interference && interference!=50 && interference!=60) ||
       !activity.begin(fixture::format,notch)) return 0;
    for(unsigned i=0;i<fixture::packets;i++) {
        auto &row=rows[i];
        std::fill_n(row,11,0.f);
        if(mode==unsigned(fixture::Pattern::Gap) && i==230) continue;
        auto p=fixture::signal(i,fixture::Pattern(mode),interference);
        emg::Activity::Samples filtered;
        auto r=activity.push(p,&filtered);
        for(unsigned j=0;j<128;j++) {
            float raw=float(p.adc[j])-32768;
            row[0]=std::min(row[0],raw); row[1]=std::max(row[1],raw);
            row[2]=std::min(row[2],filtered[j]); row[3]=std::max(row[3],filtered[j]);
        }
        row[4]=r.ratio; row[5]=int(r.state); row[6]=int(r.event);
        row[7]=r.segment.startUs/1000.f; row[8]=r.segment.endUs/1000.f;
        row[9]=r.segment.channels; row[10]=r.faults;
    }
    return int(uintptr_t(rows));
}

// Separate virtual session for the continuous-writing lab. No access to trace.
API(strokeBegin)(unsigned mode,unsigned adapt) {
    hintCount=0;
    proof.valid=false;
    return mode<=5 && lab.begin(emg::Alignment::nominal(),static_cast<emg::Cadence>(mode),profile.count?&profile.value:nullptr,adapt==1);
}
API(durationScale)() { return int(lab.writer.adaptation().permille()); }
API(strokeStep)(unsigned id,unsigned pos,unsigned duration,unsigned seed,unsigned fault,unsigned shape) {
    auto& row=strokeRow;
    if(!lab.writer.active() || duration>144 || shape>6 || id>24 || fault>2) return 0;
    const unsigned style=shape>4?shape-4:0;
    auto r=lab.step(id,pos,duration,seed,fault,style?fixture::Shape::Regular:static_cast<fixture::Shape>(shape),style);
    if(r.added && profile.count) {
        row[10]=float(r.segment.startUs);
        row[11]=float(r.segment.endUs);
        std::copy_n(lab.model.last.begin(),64,row+12);
    } else std::fill_n(row+10,66,0.f);
    if(r.added && hintCount<hangul::Text::limit) {
        const auto &p=r.prediction;
        hints[hintCount++]={symbols[p.id],p.runner>=0?symbols[p.runner]:char32_t(0),p.gap};
    }
    row[0]=r.ratio; row[1]=float(r.event);
    row[2]=r.added?r.prediction.id:-1;
    row[3]=r.prediction.gap;
    row[4]=r.segment.startUs/1000.f;
    row[5]=r.segment.endUs/1000.f;
    row[6]=lab.writer.active();
    row[7]=r.learnedEdge;
    row[8]=r.estimatedDelay;
    row[9]=r.adapted?r.prediction.runner:-1;
    return int(uintptr_t(row));
}
API(strokeSpace)() { return lab.ctl.edit(U' ',lab.ctl.band.epoch,lab.now()); }
API(strokePreview)() {
    static char32_t buffer[hangul::Text::limit+1];
    const auto text=lab.ctl.draft().preview();
    std::copy_n(text.data.begin(),text.size,buffer);
    buffer[text.size]=0;
    return int(uintptr_t(buffer));
}
API(strokeKeys)(unsigned cp,unsigned offset) {
    const corr::Basic keys(cp);
    // One 32-bit chunk carries six labels. A syllable can need seven.
    if(offset>=keys.size) return 0;
    unsigned result=0;
    for(unsigned i=0;i<6 && i+offset<keys.size;i++)
        result|=unsigned(symbols.find(keys.data[i+offset])+1)<<(5*i);
    return int(result);
}

// The JS side can request review, never dispatch. A negative index of -1
// selects the original. Every other selection must refer to a current result.
API(proofReset)() { proof={}; return 1; }
API(proofBuffer)() { return int(uintptr_t(proof.buffer)); }
API(proofWord)(unsigned length,int feedback) {
    if(length>8) return 0;
    std::u32string_view s(proof.buffer,length);
    if(feedback) { proof.engine.prefer(s); return 1; }
    return proof.engine.add(s);
}
API(proofRemember)(int index) {
    if(!proof.valid) return 0;
    if(index==-1) return proof.engine.remember(proof.source.view());
    auto choice=proof.engine.get(unsigned(index));
    return choice?int(proof.engine.remember(choice->text.view())):0;
}
API(proofRun)(unsigned mode,unsigned length) {
    proof.valid=false;
    if(mode>2 || length>hangul::Text::limit) return -1;
    proof.fromDraft=mode==2;
    if(mode==0) {
        proof.source={};
        if(!proof.source.append(proof.buffer,length)) return -1;
    } else if(mode==1) {
        if(!lab.writer.active() || !hintCount || lab.writer.stats.invalid) return -1;
        proof.source=lab.ctl.draft().preview();
    } else proof.source=ctl.draft().preview();
    if(!proof.source.size) return -1;
    proof.interval=ctl.interval();
    proof.epoch=ctl.band.epoch;
    proof.valid=true;
    return proof.engine.suggest(proof.source.view(),mode==1?hints:nullptr,hintCount);
}
API(proofRead)(int index) {
    if(!proof.valid) return -1;
    auto choice=proof.engine.get(unsigned(index));
    if(!choice && index!=-1) return -1;
    const auto &text=choice?choice->text:proof.source;
    std::copy_n(text.data.begin(),text.size,proof.buffer);
    proof.buffer[text.size]=0;
    return choice?int(choice->why):0;
}
API(proofApply)(int index) {
    if(!proof.valid) return 0;
    auto choice=proof.engine.get(unsigned(index));
    if(!choice && (index!=-1 || proof.fromDraft)) return 0;
    auto before=proof.fromDraft?proof.source.view():std::u32string_view{};
    auto after=choice?choice->text.view():proof.source.view();
    if(!ctl.replaceDraft(before,after,proof.interval,proof.epoch,now)) return 0;
    proof.valid=false;
    return 1;
}

// Synthetic-only, no shared draft state. Input slots 0..23 are basic label IDs.
// The output contains counts, predictions, gaps and peak filtered RMS per bin.
static uint32_t wearIds[wear::limit];
API(wearLabels)() { return int(uintptr_t(wearIds)); }
API(wearRun)(unsigned n,unsigned rotation,unsigned spill,unsigned fatigue,unsigned contact,
             unsigned noise,unsigned motion,unsigned hum,unsigned notch,unsigned duration,
             unsigned channel,uint32_t seed) {
    constexpr unsigned offset=8+2*wear::limit+8*wear::bins;
    static uint32_t data[offset+11+2*wear::limit];
    if(!n || n>wear::limit) return 0;
    wear::Schedule plan{n};
    for(unsigned i=0;i<n;i++) {
        if(wearIds[i]>=24) return 0;
        plan.ids[i]=uint8_t(wearIds[i]);
    }
    wear::Settings s{rotation,spill,fatigue,contact,noise,motion,hum,notch,duration,channel,seed};
    std::fill_n(data,std::size(data),0u);
    auto observe=[&](const Packet& packet,const emg::Reading& r) {
        auto *bin=data+8+2*wear::limit+8*(packet.seq*wear::bins/plan.packets(s));
        for(unsigned c=0;c<8;c++) bin[c]=std::max(bin[c],uint32_t(r.rms[c]+.5f));
    };
    wear::Result out;
    wear::Protection guard;
    Classifier model(check::trained);
    if(!wear::evaluate(plan,s,out,[&](const Features& x){ return model.predict(x); },observe,&guard)) return 0;
    // Preserve the original uncorrected ABI. Store signed eighths biased by 32.
    uint32_t* g=data+offset;
    g[0]=unsigned(guard.alignment.status());
    g[1]=unsigned(guard.alignment.eighths()+32);
    g[2]=guard.correct; g[3]=guard.wrong; g[4]=guard.rejected; g[5]=guard.blocked;
    g[6]=guard.acceptedExtra; g[7]=guard.blockedExtra; g[8]=guard.missed;
    g[9]=guard.extra; g[10]=guard.faults;
    for(unsigned i=0;i<n;i++) {
        g[11+2*i]=unsigned(guard.decisions[i]+2);
        g[12+2*i]=unsigned(guard.gates[i]);
    }
    data[0]=out.fingerprint;
    data[1]=out.correct; data[2]=out.wrong; data[3]=out.rejected; data[4]=out.missed;
    data[5]=out.extra; data[6]=out.acceptedExtra; data[7]=out.faults;
    for(unsigned i=0;i<n;i++) {
        data[8+2*i]=unsigned(out.rows[i].prediction+2);
        data[9+2*i]=unsigned(out.rows[i].gap);
    }
    return int(uintptr_t(data));
}

// The workload owns its mock band, controller and sink. Never touch the open draft.
API(bleLoad)(unsigned phase,unsigned cpu,unsigned capacity,unsigned pause,
             unsigned bandInterval,unsigned phoneInterval,unsigned gestures) {
    load::Simulation lab;
    load::Result r;
    if(!lab.run({phase,cpu,capacity,pause,bandInterval,phoneInterval,gestures},r)) return 0;
    static std::array<uint32_t,17> data;
    data={r.generated,r.radioLoss,r.cpuLoss,r.processed,r.windows,r.rxPeak,r.txPeak,
          r.missedBand,r.missedPhone,r.requested,r.keyboard,r.mouse,r.p95,r.maxAge,
          r.maxEmg,r.gaps,r.locked};
    return int(uintptr_t(data.data()));
}
