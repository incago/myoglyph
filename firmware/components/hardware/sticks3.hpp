#pragma once
#include <M5Unified.h>
#include "power_manager/policy.hpp"
namespace stick {
inline bool begin() {
    auto cfg=M5.config();
    cfg.output_power=false;
    cfg.internal_spk=cfg.internal_mic=cfg.internal_imu=cfg.internal_rtc=false;
    cfg.external_display_value=0;
    cfg.fallback_board=m5::board_t::board_M5StickS3;
    M5.begin(cfg);
    if(M5.getBoard()!=cfg.fallback_board) return false;
    M5.Power.setExtOutput(false);
    M5.BtnA.setHoldThresh(900);
    M5.BtnB.setHoldThresh(900);
    M5.Display.setRotation(1);
    M5.Display.setBrightness(bridge::Backlight::normal);
    return M5.Display.width()==240 && M5.Display.height()==135;
}
}
