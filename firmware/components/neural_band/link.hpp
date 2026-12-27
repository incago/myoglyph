#pragma once
#include <cstdint>
namespace bridge {
enum class Stage { Idle, Scanning, Found, Connecting, Authenticating, Streaming, Retry, Blocked, Subscribing };
struct BandLink {
    Stage stage = Stage::Idle;
    unsigned attempts = 0;
    uint32_t deadline = 0, epoch = 0;
    int battery = -1;
    uint32_t streamingSince=0, observedAt=0;
    Stage observed=Stage::Idle;
    static constexpr unsigned maxRetries=5;
    static constexpr uint32_t stableMs=30000, setupMs=10000;
    unsigned timeouts=0;
    bool ready() const { return stage == Stage::Streaming; }
    void block() { stage=Stage::Blocked; battery=-1; }
    void scan() { observed=Stage::Idle; ++epoch; stage=Stage::Scanning; battery=-1; }
    bool found() {
        if (stage != Stage::Scanning) return false;
        stage=Stage::Found; return true;
    }
    bool select(bool hasIdentity) {
        if (stage != Stage::Found) return false;
        stage=hasIdentity ? Stage::Connecting : Stage::Blocked;
        return hasIdentity;
    }
    bool connected(uint32_t session) {
        if (session != epoch || stage!=Stage::Connecting) return false;
        stage=Stage::Authenticating; return true;
    }
    bool authenticated(uint32_t session, bool verified) {
        if (session!=epoch || stage!=Stage::Authenticating) return false;
        if(verified) stage=Stage::Subscribing;
        else block();
        return verified;
    }
    bool subscribed(uint32_t session,uint32_t now) {
        if(session!=epoch || stage!=Stage::Subscribing) return false;
        stage=Stage::Streaming;
        streamingSince=now;
        return true;
    }
    void lost(uint32_t now) {
        // Duplicate disconnect callbacks must not consume a retry.
        if (stage==Stage::Blocked || stage==Stage::Idle || stage==Stage::Retry) return;
        if (ready() && now-streamingSince>=stableMs) attempts=0;
        ++epoch; battery=-1;
        if (attempts>=maxRetries) { stage=Stage::Blocked; return; }
        deadline=now+(1000u<<attempts++); stage=Stage::Retry;
    }
    bool tick(uint32_t now) {
        if(ready() && now-streamingSince>=stableMs) attempts=0;
        if(stage!=observed) { observed=stage; observedAt=now; }
        // No timeout while waiting for a person's device selection.
        if((stage==Stage::Scanning || stage==Stage::Connecting ||
            stage==Stage::Authenticating || stage==Stage::Subscribing) &&
           now-observedAt>=setupMs) {
            ++timeouts;
            lost(now);
        }
        if (stage!=Stage::Retry || int32_t(now-deadline)<0) return false;
        scan(); return true;
    }
    void stop() { ++epoch; stage=Stage::Idle; attempts=0; battery=-1; }
};
}
