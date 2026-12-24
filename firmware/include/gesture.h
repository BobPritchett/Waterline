#pragma once
#include <stdint.h>

struct Input {
    int turn=0, x=-1, y=-1;
    bool push=false;
};

// The switch sits behind the capacitive glass. A contact is only a possible
// tap until both inputs have been quiet. Any switch edge vetoes that tap.
class ScreenGesture {
    int x=-1, y=-1;
    uint32_t began=0, quietSince=0, lastSwitch=0;
    bool contact=false, cancelled=false, pushed=false;
public:
    Input update(uint32_t now, int turn, bool pressed, bool switchEdge,
                 bool click, bool valid, int tx, int ty) {
        Input event;
        event.turn=turn;
        if (pressed || switchEdge || click) {
            cancelled=true;
            lastSwitch=quietSince=now;
        } else if (now-lastSwitch>=45) pushed=false;
        if (click && !pushed) {
            event.push=true;
            pushed=true;
        }
        if (!valid) {
            // Bus failure is not a finger release.
            if (contact) cancelled=true;
            return event;
        }
        if (tx>=0) {
            if (!contact) {
                contact=true;
                x=tx; y=ty; began=now;
            }
            int dx=x-tx, dy=y-ty;
            if (dx*dx+dy*dy>22*22) cancelled=true;
            quietSince=now;
        }
        if (turn && contact) cancelled=true;
        if (!pressed && tx<0 && now-quietSince>=55) {
            if (contact && !cancelled && now-began<=650) {
                event.x=x; event.y=y;
            }
            contact=cancelled=pushed=false;
        }
        return event;
    }
};
