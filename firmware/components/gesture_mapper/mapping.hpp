#pragma once
#include "bluetooth_hid/report.hpp"
#include <string_view>
namespace bridge {
enum class Gesture : uint8_t { Index, Middle, DoubleIndex, DoubleMiddle, Left, Right, Up, Down, Hold, Pinch, CW, CCW, Count };
inline constexpr std::array<std::string_view,12> names = {
    "index", "middle", "index2", "middle2", "left", "right", "up", "down", "hold", "pinch", "cw", "ccw"
};
struct Action { std::string_view name; Report report; };
inline constexpr Action actions[] = {
    {"none",{}}, {"space",key(44)}, {"backspace",key(42)}, {"enter",key(40)},
    {"escape",key(41)}, {"left",key(80)}, {"right",key(79)}, {"up",key(82)}, {"down",key(81)},
    {"language",key(44,1)}, {"click",mouse(0,0,0,1)}, {"play",consumer(0xcd)},
    {"vol+",consumer(0xe9)}, {"vol-",consumer(0xea)}, {"scroll+",mouse(0,0,1)},
    {"scroll-",mouse(0,0,-1)}, {"mouseL",mouse(-10,0)}, {"mouseR",mouse(10,0)},
    {"mouseU",mouse(0,-10)}, {"mouseD",mouse(0,10)}, {"lang1",key(0x90)}
};
struct Mapping {
    std::array<uint8_t, names.size()> ids{1,2,3,4,5,6,7,8,9,10,12,13};
    bool assign(size_t index, std::string_view value) {
        if (index >= ids.size()) return false;
        for (size_t i=0; i<std::size(actions); ++i) {
            if (actions[i].name == value) { ids[index]=i; return true; }
        }
        return false;
    }
    Action get(size_t i) const {
        return i<ids.size() && ids[i]<std::size(actions) ? actions[ids[i]] : actions[0];
    }
};
}
