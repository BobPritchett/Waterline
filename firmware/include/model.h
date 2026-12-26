#pragma once
#include <stdint.h>
#include <time.h>
#include <math.h>

inline constexpr char firmwareBuild[]="WL-1.3.1-r3";

enum class PanelResult : uint8_t { Ok, Tcp, Timeout, Invalid, Disconnected, Memory, Ambiguous, Searching };
enum class Control : uint8_t { None, Start, Stop, SetTarget, JetsOn, JetsOff, AirOn, AirOff, Color, Restore };
struct Intent {
    Control action=Control::None;
    int view=0; // Pool, Pool Spa, Master Spa
    int value=0; // target in F for Start / SetTarget, palette index for Color
};
struct Circuit {
    char id[6]={};
    bool known=false, on=false;
    int color=-1;
};
struct Body {
    bool active=false, enabled=false;
    float temp=NAN, target=NAN;
    int heatMode=-1;
    char source[16]={}, name[32]={};
    char id[6]={};
    int mode=-1;
    bool gas=false;
    Circuit filter;
    // Derived by history
    float recent=NAN;
    int ageSec=-1, etaSec=-1;
    bool stalled=false, nearTarget=false, estimated=false;
    float etaTarget=NAN; // Forecast destination in F, independent of the controller target.
};
struct Panel {
    PanelResult result=PanelResult::Searching;
    uint32_t sampledMs=0;
    char identity[65]={};
    char property[65]={}; // SYSTEM.PROPNAME, never an identity key
    Body body[2]; // POOL, SPA
    float air=NAN;
    bool celsius=false;
    // Fresh panel telemetry only. No simulated switch state enters this struct.
    bool spaFlow=false, blowerOn=false;
    bool controllable=false;
    Circuit blower, lights[2]; // Master Spa uses lights[1]
    float fahrenheit(float t) const { return celsius ? t*1.8f+32 : t; }
    char equipment[32][36]={};
    int count=0;
};
// Internal heap only. The external PSRAM used for history is separate.
struct DeviceHealth {
    uint64_t uptimeSec=0;
    uint32_t freeBytes=0, minimumBytes=0, largestBytes=0;

    int fragmentation() const {
        if(!freeBytes || largestBytes>freeBytes)return -1;
        return int((100ULL*(freeBytes-largestBytes)+freeBytes/2)/freeBytes);
    }
};
struct Model {
    DeviceHealth device;
    uint8_t heatTo[3]{};
    bool present[3]={true,true,true};
    bool extraPool=false, namesOnly=false, reviewing=false, phoneJoined=false;
    char names[3][33]{}, defaultNames[3][33]{}, reviewNames[3][33]{};
    Panel panels[2]; // shared, therapy
    bool associated=false, hasIP=false, mdns=false, clockValid=false;
    int candidates=0, rssi=0;
    int events=0;
    bool eventStorage=false;
    char network[32]="Starting";
    char ap[24]={}, code[20]={};
    bool setup=false;
    int usbResult=0; // 1 saved, 2 failed or cancelled
    bool busy=false, warming=false, airQueued=false;
    bool canRestore[3]={};
    int restoreColor[3]={-1,-1,-1};
    uint32_t generation=0;
    char feedback[32]={};
    uint32_t completed=0;
    int controlResult=0;
    int lastView=-1;
};
struct UiOutput {
    uint8_t brightness=100;
    int defaultView=-1, defaultTarget=0;
    int renameView=-1, view=-1;
    char rename[33]{};
    bool editNames=false;
    Intent intent;
    bool startSetup=false, stopSetup=false, demo=false, cancelJets=false;
    uint32_t rgb[16]={}; // 0xRRGGBB samples clockwise from 12 o'clock
};
