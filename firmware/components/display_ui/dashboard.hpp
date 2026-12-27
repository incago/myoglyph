#pragma once
#include "hardware/sticks3.hpp"
#include "view.hpp"
#include <cstdio>
namespace stick {
using namespace bridge;
inline void draw(void *arg) {
    auto q=static_cast<QueueHandle_t>(arg);
    M5Canvas panel(&M5.Display);
    panel.setColorDepth(8); // RGB332, one byte per pixel.
    if(!panel.createSprite(240,135)) { ESP_LOGE("lcd","No buffer"); vTaskDelete(nullptr); return; }
    View v{};
    uint8_t brightness=Backlight::normal;
    while(xQueueReceive(q,&v,portMAX_DELAY)) {
        if(v.brightness!=brightness) {
            brightness=v.brightness;
            M5.Display.setBrightness(brightness);
        }
        if(!brightness) continue;
        constexpr uint32_t bg=0x081820, mint=0x71efbd, gray=0xa4becb;
        panel.fillScreen(bg);
        auto line=[&](int y,uint32_t color,const char *s,int sz=1) {
            panel.setTextColor(color); panel.setTextSize(sz); panel.drawString(s,10,y);
        };
        char text[60];
        char pct[10]="--";
        if(v.charge>=0 && v.charge<=100) snprintf(pct,sizeof(pct),"%d%%",v.charge);
        snprintf(text,sizeof(text),"MYOGLYPH   %s   %s",v.armed?"INPUT ON":"LOCKED",pct);
        line(8,v.armed?0xffc263:mint,text);
        line(26,0xffffff,modes[unsigned(v.mode)],2);
        snprintf(text,sizeof(text),"HID %s   BAND %s",v.link.reports?"SECURE":v.link.pairing?"PAIRING":v.link.connected?"WAIT":"OFF",
            band_probe_label(v.link.band));
        line(51,gray,text);
        if(v.link.pin) {
            snprintf(text,sizeof(text),"%06lu",(unsigned long)(v.link.pin-1));
            line(76,mint,text,2); line(111,gray,"Enter PIN on your own device");
        } else {
            switch(v.mode) {
                case Mode::Standby:
                    line(72,mint,v.link.band==BAND_CONFIRM ? "Hold B / Test GATT + CoC" : "Hold A / Pair     Hold B / Scan");
                    break;
                case Mode::Gesture:
                    snprintf(text,sizeof(text),"%s  >  %s",v.gesture,v.action);
                    line(69,mint,text); line(84,gray,"A next / hold A edit / hold B save"); break;
                case Mode::Writing:
#ifdef MYOGLYPH_KO
                    line(66,mint,"A next / hold A undo / hold B clear");
                    panel.setFont(&fonts::efontKR_16);
                    panel.drawString(v.preview[0]?v.preview:"...",10,79);
                    panel.setFont(&fonts::Font0);
#else
                    line(69,mint,"No language data bundled");
                    line(85,gray,"Use MyoGlyph Manager");
#endif
                    break;
                case Mode::Debug:
                    snprintf(text,sizeof(text),"SRAM %uK  PSRAM %uK  stack %u",v.heapKB,v.ramKB,v.stack);
                    line(69,mint,text);
                    snprintf(text,sizeof(text),"Sent %u  Errors %u",v.sent,v.errors);
                    line(84,gray,text); break;
                case Mode::KeyTest: {
                    line(69,mint,v.armed?"A sends / B stops":"Hold A arm / Hold B choose");
                    if(v.test) {
                        line(85,gray,actions[v.test].name.data());
                        break;
                    }
#ifdef MYOGLYPH_KO
                    constexpr const char* letters[]={"ㅎ","ㅏ","ㄴ","ㄱ","ㅡ","ㄹ"};
                    snprintf(text,sizeof(text),"2-set  %u/6",v.steps);
                    line(85,gray,text);
                    panel.setFont(&fonts::efontKR_16);
                    panel.drawString(letters[v.steps%6],196,69);
                    panel.setFont(&fonts::Font0);
#else
                    snprintf(text,sizeof(text),"Number row  %u/6",v.steps);
                    line(85,gray,text);
#endif
                    break;
                }
#ifdef GLASS5IDE_MOCK_CNN
                case Mode::Training:
                    line(69,mint,"Mock model / HID off");
                    line(85,gray,"Hold A save / Hold B test USB G5S");
                    break;
#endif
                default: line(71,mint,"No live EMG  /  HID blocked"); break;
            }
            line(101,gray,v.notice);
            line(118,mint,v.armed?"B  STOP INPUT":"B  Next mode");
        }
        panel.pushSprite(0,0);
    }
}
}
