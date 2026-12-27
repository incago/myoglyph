#include "esp_log.h"
#include "driver/usb_serial_jtag.h"
#include "diagnostics/health.hpp"
#include "esp_pm.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "device_config/settings.hpp"
#include "hardware/usb_link.hpp"
#include "display_ui/dashboard.hpp"
#ifdef MYOGLYPH_KO
#include "hangul_input/correction.hpp"
#endif
#include "power_manager/policy.hpp"
#include "input_controller/loop_guard.hpp"
#ifdef GLASS5IDE_MOCK_CNN
#include "diagnostics/band_check.hpp"
#include "diagnostics/personal_check.hpp"
#include "diagnostics/english_check.hpp"
#include "diagnostics/emg_fixture.hpp"
#include "diagnostics/live_check.hpp"
#include "weights.hpp"
#include "fixture.hpp"
namespace temporal {
#include "tcn.hpp"
}
static_assert(trained.synthetic && temporal::trained.synthetic, "Synthetic diagnostic only");
#endif
using namespace bridge;
static Health health;
#ifdef GLASS5IDE_MOCK_CNN
extern const uint8_t cnnStart[] asm("_binary_model_g5m_start");
extern const uint8_t cnnEnd[] asm("_binary_model_g5m_end");
extern const uint8_t tcnStart[] asm("_binary_tcn_g5m_start");
extern const uint8_t tcnEnd[] asm("_binary_tcn_g5m_end");
static models::Bank savedModel(false,true);
static models::ModelNvs modelStorage;
static bool checkModel(const Portable& candidate) {
    return expected_id>=0 && candidate.predict(sample,true).id==expected_id;
}
static const char* savedStatus() {
    if(savedModel.ioError) return "Storage error";
    if(savedModel.active<0) return savedModel.damaged?"No valid model":"No saved model";
    if(savedModel.damaged) return savedModel.active?"Recovered B":"Recovered A";
    return savedModel.active?"Model B ready":"Model A ready";
}
static const char* saveNext() {
    const bool useTcn=savedModel.active>=0 && !savedModel.payload()[4];
    const auto bytes=useTcn?tcnStart:cnnStart;
    const unsigned size=unsigned((useTcn?tcnEnd:cnnEnd)-bytes);
    auto update=savedModel.install(modelStorage,bytes,size,checkModel);
    if(update==models::Update::Invalid) return "Model rejected";
    if(update==models::Update::StorageError) return "Save failed";
    return savedStatus();
}
// Diagnostic build only. Measure processing without sample generation or HID.
static void testActivity() {
    emg::Activity detector;
    detector.begin(fixture::format);
    unsigned completed=0, faults=0;
    int64_t total=0,worst=0;
    for(unsigned i=0;i<fixture::packets;i++) {
        auto p=fixture::signal(i,fixture::Pattern::Writing);
        const auto start=esp_timer_get_time();
        auto r=detector.push(p);
        int64_t elapsed=esp_timer_get_time()-start;
        total+=elapsed;
        worst=std::max(worst,elapsed);
        if(r.event==emg::Event::Complete) ++completed;
        else if(r.event!=emg::Event::None && r.event!=emg::Event::Start && r.event!=emg::Event::Ready) ++faults;
    }
    const bool ok=completed==3 && !faults && detector.finish()==emg::Event::None;
    health.emgMax=unsigned(worst);
    if(ok) health.checks|=Health::Emg;
    ESP_LOGI("mock","EMG %s, %u segments, mean %lld us, max %lld us, state %u B",
        ok?"pass":"fail",
        completed,(long long)(total/fixture::packets),(long long)worst,unsigned(sizeof(detector)));
}
#endif
struct Wireless final: Sink {
    uint32_t generation=0;
    bool send(const Report &r) override {
        return radio_send(generation,r.id,r.data.data(),r.length);
    }
};
extern "C" void app_main() {
    // Never erase NVS or prior pairings to recover from a failed init.
    ESP_ERROR_CHECK(nvs_flash_init());
    if(!stick::begin()) { ESP_LOGE("board","StickS3 display not detected"); return; }
    esp_pm_config_t pm{};
    pm.min_freq_mhz=80; pm.max_freq_mhz=240;
    esp_pm_configure(&pm); // No forced sleep while BLE is active.
    auto views=xQueueCreate(1,sizeof(stick::View));
    if(!views || xTaskCreate(stick::draw,"display",6144,views,2,nullptr)!=pdPASS) return;
#ifdef GLASS5IDE_MOCK_CNN
    health.diagnostic=1;
    const bool dataOk=bandSelfTest();
    if(dataOk) health.checks|=Health::DataX;
    ESP_LOGI("mock","DataX %s",dataOk?"pass":"fail");
    testActivity();
    // Diagnostic images only. Never feed synthetic letters to Wireless.
    if(auto memory=heap_caps_malloc(sizeof(check::EnglishTrial),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)) {
        auto trial=new(memory) check::EnglishTrial();
        unsigned hits=0;
        if(trial->load()) for(unsigned i=0;i<46;i++) hits+=trial->run(i,900+i)==int(i);
        ESP_LOGI("mock","G5E1 synthetic %u/46",hits);
        trial->~EnglishTrial();
        heap_caps_free(memory);
    } else ESP_LOGW("mock","G5E1 diagnostic unavailable");
    const auto beginStroke=esp_timer_get_time();
    using namespace check::habit;
    static PortableHabits profile;
#ifdef GLASS5IDE_PERSONAL_CHECK
    const auto writerID=localWriter;
#else
    const auto writerID=demoWriter;
#endif
    const bool loaded=profile.load(packed,sizeof(packed),modelID,writerID,true);
    const auto scores=loaded?compare(profile.value):Scores{};
    ESP_LOGI("mock","G5P1 %u labels, synthetic %u: base %u personal %u fixed %u harmed %u rejected %u",
             profile.count,scores.total,scores.base,scores.personal,scores.fixed,scores.harmed,scores.rejected);
    health.labels=profile.count;
    if(loaded) {
        health.checks|=Health::Profile;
        const auto fit=refit(profile.value,4,4);
        if(fit.ready()) {
            health.checks|=Health::Alignment;
            const auto trial=replay(profile.value,fit,4,150);
            ESP_LOGI("mock","Live shift %d/8, fixed %d aligned %d live %d of %d, duration %d/1000",
                     trial.shift,trial.fixed,trial.aligned,trial.live,trial.total,trial.scale);
        } else ESP_LOGW("mock","Live calibration unavailable for these synthetic prompts");
    }
    const bool strokeOK=loaded && check::continuous(&profile.value);
    if(strokeOK) health.checks|=Health::Continuous;
    ESP_LOGI("mock","Continuous %s, total %lld us, history %u B",strokeOK?"pass":"fail",
             (long long)(esp_timer_get_time()-beginStroke),unsigned(sizeof(emg::Strokes)));
#endif
    ESP_ERROR_CHECK(radio_init());
    Wireless sink;
    Controller c(sink);
    settings(c.mapping,false);
    // A local button exercise only. No route from these samples to Wireless.
#ifdef MYOGLYPH_KO
    constexpr auto testKeys=U"ㅎㅏㄴㄱㅡㄹ";
    constexpr auto hint="Set Korean 2-set first";
    constexpr std::u32string_view lesson=U"ㅎㅏㄴㄱㅡㄹ Mac2 ㅈㅗㅎㅇㅏ!";
    hangul::Draft practice;
    // Keep the small beam and candidates outside the main task stack.
    static hangul::correction::Corrector proof;
    constexpr std::u32string_view example=U"전통 시잔";
    unsigned reviewStep=0;
#else
    constexpr auto testKeys=U"123456";
    constexpr auto hint="Check number row";
#endif
    Backlight light;
    static usb::Console console;
    console.init(light);
    BatterySchedule battery;
    uint32_t paint=0, lastStats=0;
    unsigned selection=0, count=0, test=0;
    const char *notice="Ready";
#ifdef GLASS5IDE_MOCK_CNN
    // Synthetic checks only, before arming. No output to Controller or HID.
    auto benchmark=[](const char *name,const auto& weights,unsigned& timing) {
        Classifier model(weights);
        const auto start=esp_timer_get_time();
        const auto prediction=model.predict(sample);
        const auto elapsed=esp_timer_get_time()-start;
        timing=unsigned(elapsed);
        const bool ok=prediction.id==expected_id && expected_id>=0;
        ESP_LOGI("mock","%s INT8 %s, inference %lld us, weights %u B, hidden %u B",
                 name,ok?"pass":"fail",(long long)elapsed,unsigned(sizeof(weights)),model.scratchBytes);
        return ok;
    };
    savedModel.restore(modelStorage,checkModel);
    const char* storageNotice=savedStatus();
    using Trial=check::PersonalTrial<usb::StorageNvs>;
    auto trialMemory=heap_caps_malloc(sizeof(Trial),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    auto trial=trialMemory?new(trialMemory) Trial(console.store):nullptr;
    ESP_LOGI("mock","G5M %s, generation %lu",storageNotice,(unsigned long)savedModel.generation);
    const bool cnnOK=benchmark("CNN",trained,health.cnnUs);
    if(cnnOK) health.checks|=Health::Cnn;
    const bool tcnOK=benchmark("TCN",temporal::trained,health.tcnUs);
    if(tcnOK) health.checks|=Health::Tcn;
    const char *result=cnnOK && tcnOK && strokeOK?"MOCK CNN+TCN OK":"MOCK MODEL FAIL";
#endif
    stick::View previous{};
    bool painted=false;
    int charge=-1, publishedCharge=-1;
    uint32_t lastHealth=0;
    LoopGuard guard;
    bool consume=false;
    for(;;) {
        M5.update();
        uint32_t now=esp_timer_get_time()/1000;
        auto s=radio_read();
        if(s.generation!=sink.generation) {
            c.disable(); sink.generation=s.generation; c.host(s.reports);
            notice=s.failed?"HID error / input off":s.reports?"Reports subscribed":"Input off";
        }
        if(guard.stalled(now)) {
            c.disable();
            consume=true;
            count=0;
            notice="Loop delay / input off";
        }
        c.tick(now);
        auto &a=M5.BtnA, &b=M5.BtnB;
        bool pressed=a.isPressed() || b.isPressed();
        if(light.update(now,pressed,console.open || c.armed() || s.pin || s.pairing || band_busy(s.band) || s.band==BAND_CONFIRM)) consume=true;
        if(b.wasPressed() && c.armed()) {
            c.disable(); consume=true; notice="Stopped";
        }
        if(a.isPressed() && b.isPressed()) { c.disable(); consume=true; }
        if(!consume && !s.pin) {
            if(b.wasClicked()) {
                c.setMode(Mode((unsigned(c.mode)+1)%std::size(modes)));
#ifdef MYOGLYPH_KO
                practice.clear(); reviewStep=0;
#endif
                notice="Input off"; count=0; test=0;
            } else if(c.mode==Mode::Standby) {
                if(a.wasHold()) notice=radio_pair()?"Pair unavailable":"HID visible for 60s";
                if(b.wasHold()) notice=radio_probe(s.band==BAND_CONFIRM)?"Probe unavailable":"Band test / input off";
            } else if(c.mode==Mode::Gesture) {
                auto &id=c.mapping.ids[selection];
                if(a.wasClicked()) selection=(selection+1)%names.size();
                if(a.wasHold()) { id=(id+1)%std::size(actions); notice="Unsaved mapping"; }
                if(b.wasHold()) notice=settings(c.mapping,true)?"Mapping saved":"Save failed";
#ifdef MYOGLYPH_KO
            } else if(c.mode==Mode::Writing) {
                if(b.wasHold()) { practice.clear(); reviewStep=0; }
                else if(a.wasHold()) {
                    if(reviewStep) --reviewStep;
                    else practice.erase();
                } else if(a.wasClicked()) {
                    if(practice.size()<lesson.size()) practice.mixed(lesson[practice.size()]);
                    else if(!reviewStep && proof.suggest(example)) reviewStep=1;
                    else if(reviewStep==1) reviewStep=2;
                }
#endif
#ifdef GLASS5IDE_MOCK_CNN
            } else if(c.mode==Mode::Training && b.wasHold() && trial && !trial->running &&
                      !s.pairing && !band_busy(s.band) && s.band!=BAND_CONFIRM) {
                c.disable();
                storageNotice=trial->begin(now);
            } else if(c.mode==Mode::Training && a.wasHold() && (!trial || !trial->running)) {
                c.disable();
                storageNotice=saveNext();
#endif
            } else if(c.mode==Mode::KeyTest) {
                if(b.wasHold()) {
                    test=(test+1)%std::size(actions);
                    notice="Input off";
                } else if(a.wasHold()) {
                    if(c.armed()) { c.disable(); notice="Stopped"; }
                    else { count=0; notice=c.arm(now)?(test?"Check target app":hint):"Connect keyboard first"; }
                } else if(a.wasClicked() && c.armed()) {
                    if(test) notice=c.testAction(test,now)?"Report sent":"Check subscription";
                    else if(c.testKey(testKeys[count],now) && ++count==6) {
                        c.disable(); notice="Test finished";
                    }
                }
            }
        }
#ifdef GLASS5IDE_MOCK_CNN
        if(trial && trial->running)
            storageNotice=trial->tick(now,c.mode==Mode::Training && !s.pin && !s.pairing &&
                                     !band_busy(s.band) && s.band!=BAND_CONFIRM && !c.armed());
#endif
        const bool safe=c.mode==Mode::Debug && !c.armed() && !c.pending() && !s.pin &&
                        !s.pairing && !band_busy(s.band) && s.band!=BAND_CONFIRM;
        console.poll(now,usb_serial_jtag_is_connected(),safe,!consume && a.wasHold(),light);
        // Process the stop button before advancing a confirmed batch.
        if(c.pending() && !consume && !s.pin) c.sendNext(now);
        if(!pressed) consume=false;
        if(!s.ready) publishedCharge=-1;
        if(battery.due(now,light.asleep,s.connected)) {
            int level=M5.Power.getBatteryLevel();
            if(s.ready && level>=0 && level<=100 && level!=publishedCharge) {
                radio_battery(level);
                publishedCharge=level;
            }
            charge=level;
        }
        // Joining the USB console after boot must not require a reset.
        if(now-lastHealth>=2000) {
            lastHealth=now;
            if(usb_serial_jtag_is_connected()) {
#ifdef GLASS5IDE_MOCK_CNN
                health.slot=savedModel.active;
                health.damaged=savedModel.damaged;
                health.storageError=savedModel.ioError;
#endif
                static char line[384];
                constexpr auto internal=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
                const int length=health.format(line,sizeof(line),now,s,charge,
                    heap_caps_get_free_size(internal),heap_caps_get_minimum_free_size(internal),
                    heap_caps_get_free_size(MALLOC_CAP_SPIRAM),uxTaskGetStackHighWaterMark(nullptr),
                    c.armed(),c.errors);
                if(length>0 && length<int(sizeof(line))) ESP_LOGI("health","%s",line);
            }
        }
        if(!painted || previous.brightness!=light.brightness() ||
           (!light.asleep && int32_t(now-paint)>=0)) {
            paint=now+150;
            const char *message=c.mode==Mode::Writing?"Local practice / HID off":notice;
#ifdef GLASS5IDE_MOCK_CNN
            if(c.mode==Mode::Writing) message=result;
            if(c.mode==Mode::Training) message=storageNotice;
#endif
#ifdef MYOGLYPH_KO
            if(c.mode==Mode::Writing && !reviewStep && practice.size()<lesson.size())
                message=input::latin(lesson[practice.size()])?"EN / local only":"KO / local only";
#else
            if(c.mode==Mode::Writing) message="Base / HID off";
#endif
            if(c.mode==Mode::Debug) message=!console.link?"USB unavailable":console.open?"USB WRITE / hold A lock":"USB locked / hold A allow 60s";
            const bool debug=c.mode==Mode::Debug && !light.asleep;
            const bool sample=debug && (!painted || !previous.brightness ||
                previous.mode!=Mode::Debug || now-lastStats>=1000);
            if(sample) lastStats=now;
            stick::View view{c.mode,s,charge,c.armed(),light.brightness(),count,test,
                sample?unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)/1024):previous.heapKB,
                sample?unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)/1024):previous.ramKB,
                sample?unsigned(uxTaskGetStackHighWaterMark(nullptr)):previous.stack,c.sent,c.errors,
                names[selection].data(),c.mapping.get(selection).name.data(),message};
#ifdef MYOGLYPH_KO
            if(!light.asleep && c.mode==Mode::Writing) {
                if(reviewStep==1) {
                    hangul::Text original;
                    original.append(example.data(),example.size());
                    original.utf8(view.preview);
                    view.notice="A review / HID off";
                } else if(reviewStep==2) {
                    proof.get(0)->text.utf8(view.preview);
                    view.notice="Suggestion / HID off";
                } else practice.preview().utf8(view.preview);
            }
#endif
            if(!painted || stick::changed(previous,view)) {
                xQueueOverwrite(views,&view);
                previous=view;
                painted=true;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(light.asleep?40:10));
    }
}
