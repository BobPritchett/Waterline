#include "board.h"
#include "ui.h"
#include "connectivity.h"
#include "history.h"
#include "panel.h"
#include "events.h"
#include <mbedtls/sha256.h>
#include <esp_system.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <Preferences.h>

SET_LOOP_TASK_STACK_SIZE(24576);
namespace {
constexpr auto& build=firmwareBuild;
// UI preferences live separately from the controller bindings, login and
// worker. Saving a start temperature never queues an equipment intention.
Preferences defaults;
uint8_t starts[4]={89,104,104,89};
const char* keys[]={"pool","spa","filtration","pool2"};
int targetSlot(int view,bool extra){return view==2 && extra?3:view;}
Model live;
UiOutput output;
bool touchOk, protocolOk, logOk, mappingOk, uiOk;
uint32_t actions=0, taps=0, pushes=0;

// One allocator snapshot per second for both the dial and the USB report.
// The allocator tracks low watermarks even between our samples.
const DeviceHealth& deviceHealth(){
    static DeviceHealth sample{UINT64_MAX};
    const uint64_t seconds=esp_timer_get_time()/1000000;
    if(sample.uptimeSec!=seconds){
        multi_heap_info_t info{};
        heap_caps_get_info(&info,MALLOC_CAP_INTERNAL);
        sample={seconds,info.total_free_bytes,info.minimum_free_bytes,info.largest_free_block};
    }
    return sample;
}

void health(){
    const auto& device=deviceHealth();
    Serial.printf("WL %s up=%llu boot=%d touch=%d tests=%d%d%d%d wifi=%d ip=%d mdns=%d found=%d panels=%d,%d time=%d log=%d days=%d demo=%d inputs=%lu heap=%u stack=%u setup=%d recovered=%d taps=%lu pushes=%lu usbResult=%d\n",
        build,(unsigned long long)device.uptimeSec,int(esp_reset_reason()),touchOk,protocolOk,logOk,mappingOk,uiOk,
        live.associated,live.hasIP,live.mdns,live.candidates,int(live.panels[0].result),
        int(live.panels[1].result),live.clockValid,historyWritable(),historyDays(),output.demo,actions,
        unsigned(device.freeBytes),unsigned(uxTaskGetStackHighWaterMark(nullptr)),live.setup,recoveredMinutes(),taps,pushes,live.usbResult);
    auto& a=live.panels[0];auto& b=live.panels[1];
    Serial.printf("WL ctrl=%d%d gas=%d%d%d%d lights=%d%d%d blower=%d%d busy=%d done=%lu result=%d warm=%d queued=%d view=%d\n",
        a.controllable,b.controllable,a.body[0].gas,a.body[1].gas,b.body[0].gas,b.body[1].gas,
        a.lights[0].known,a.lights[1].known,b.lights[1].known,a.blower.known,b.blower.known,
        live.busy,live.completed,live.controlResult,live.warming,live.airQueued,live.lastView);
    Serial.printf("WL screen=%d brightness=%d present=%d%d%d properties=%d%d naming=%d verify=%d uiTest=%d minHeap=%u largest=%u fragPct=%d events=%d stored=%d dropped=%u learned=%d,%d,%d,%d\n",
        output.view,int(output.brightness),live.present[0],live.present[1],live.present[2],
        !!live.panels[0].property[0],!!live.panels[1].property[0],live.namesOnly,live.reviewing,uiFailureLine,
        unsigned(device.minimumBytes),unsigned(device.largestBytes),device.fragmentation(),
        live.events,int(live.eventStorage),eventsDropped(),heatingSamples(0),heatingSamples(1),
        heatingSamples(2),heatingSamples(3));
}

// Compare observations with the PC monitor without logging telemetry or identifiers.
void compare(){
    for(int i=0;i<2;i++){
        const auto& p=live.panels[i];
        if(!live.hasIP || p.result!=PanelResult::Ok || millis()-p.sampledMs>90000)continue;
        const auto& a=p.body[0];const auto& b=p.body[1];
        auto dec=[](float t){return isfinite(t)?int(lroundf(t*10)):-9999;};
        char buf[180];
        snprintf(buf,sizeof(buf),"%s,%d,%d,%d,%d,%d,%d,%d,%d,%d",p.identity,dec(p.air),
            a.active,dec(a.temp),dec(a.target),a.heatMode,b.active,dec(b.temp),dec(b.target),b.heatMode);
        uint8_t hash[32];
        mbedtls_sha256((const unsigned char*)buf,strlen(buf),hash,0);
        Serial.printf("MATCH %d ",i);
        for(auto byte:hash) Serial.printf("%02x",byte);
        Serial.println();
    }
}
enum class Preview { Live,Device,Help,Video,About,Notices,Licenses,Warmup };
void frame(Preview page=Preview::Live);
bool privateScreen=true;
void usb(){
    static char line[1024];
    static size_t used=0;
    static bool overflow=false;
    static uint32_t lastByte=0;
    if(used && millis()-lastByte>4000){
        memset(line,0,sizeof(line));used=0;overflow=false;
    }
    for(int i=0;i<256 && Serial.available();i++){
        char c=Serial.read();
        lastByte=millis();
        if(c=='\r')continue;
        if(c!='\n'){
            if(used<sizeof(line)-1)line[used++]=c;
            else overflow=true;
            continue;
        }
        if(!overflow){
            if(!strcmp(line,"STATUS"))health();
            else if(!strcmp(line,"EXPORT EVENTS") || !strcmp(line,"EXPORT HISTORY")){
                if(!privateScreen && !live.setup)startExport(line[7]=='H');
                else Serial.println("WL EXPORT ABORT");
            }
            else if(!strcmp(line,"FRAME"))frame();
            else if(!strcmp(line,"FRAME DEVICE"))frame(Preview::Device);
            else if(!strcmp(line,"FRAME HELP"))frame(Preview::Help);
            else if(!strcmp(line,"FRAME VIDEO"))frame(Preview::Video);
            else if(!strcmp(line,"FRAME ABOUT"))frame(Preview::About);
            else if(!strcmp(line,"FRAME NOTICES"))frame(Preview::Notices);
            else if(!strcmp(line,"FRAME LICENSES"))frame(Preview::Licenses);
            else if(!strcmp(line,"FRAME WARMUP"))frame(Preview::Warmup);
            else if(!strcmp(line,"COMPARE"))compare();
            else if(!strcmp(line,"REJOIN") && !reconnectWifi())Serial.println("WL busy");
            else if(!strncmp(line,"SETUP ",6)){
                bool accepted=live.setup && provision(line+6);
                Serial.println(accepted?"WL setup queued":"WL setup refused");
            }
        }
        memset(line,0,sizeof(line));used=0;overflow=false;
    }
}
// Never expose setup credentials over USB, including via display diagnostics.
uint32_t refusedAt=0;
void frame(Preview page){
    if(privateScreen || live.setup || !Serial)return;
    bool deviceOnly=page!=Preview::Live;
    // Read-only preview uses the same renderer without navigating the live
    // dial or changing what a physical press would do.
    LGFX_Sprite preview;
    if(deviceOnly){
        const auto device=deviceHealth();
        preview.setPsram(true);
        preview.setColorDepth(16);
        if(!preview.createSprite(240,240))return;
        preview.setTextWrap(false,false);
        if(page==Preview::Device)drawDevicePage(preview,device);
        if(page==Preview::Help)drawHelpPreview(preview,live);
        if(page==Preview::Video)drawVideoPage(preview);
        if(page==Preview::About || page==Preview::Notices)drawAboutPage(preview,page==Preview::Notices);
        if(page==Preview::Licenses)drawAboutPage(preview,2);
        if(page==Preview::Warmup)drawWarmupPreview(preview);
    }
    Serial.println("FRAME 240 240 RGB565BE");
    const uint8_t* row=static_cast<const uint8_t*>((deviceOnly?preview:canvas).getBuffer());
    for(int y=0;y<240;y++,row+=480)if(Serial.write(row,480)!=480)break;
}

void modal(const Input& input){
    static bool manual=false,approve=false,joined=false,reviewing=false;
    output={};
    if(!privateScreen || reviewing!=live.reviewing){
        manual=approve=joined=false;
        reviewing=live.reviewing;
    }
    privateScreen=true;
    canvas.fillScreen(0x061322u);
    canvas.drawArc(120,120,117,114,0,360,0x2b586bu);
    constexpr uint32_t mint=0x8de5d9,blue=0xaedcee;
    if(live.reviewing){
        if(input.turn)approve=input.turn>0;
        label("EQUIPMENT",36,blue);
        int y=63;
        for(auto& name:live.reviewNames)if(*name){label(name,y);y+=21;}
        label("Setup code",132,blue);
        label(live.code,150,mint);
        label(approve?"Save network":"Cancel",177,0xffce7d);
        label("Turn, then press",197);
        if(input.push){
            if(!approve)setupWifi(false);
            else if(!confirmTrial())refusedAt=millis();
        }
        return;
    }
    if(!joined && live.phoneJoined){manual=true;joined=true;}
    if(input.turn)manual=input.turn>0;
    if(!manual){
        label("SCAN TO JOIN",29,blue);
        char text[80];
        snprintf(text,sizeof(text),"WIFI:T:WPA;S:%s;P:%s;;",live.ap,live.code);
        canvas.qrcode(text,64,42,112,3,true);
        label(live.ap,165);
        label("Turn for code",184,mint);
    }else{
        label(live.namesOnly?"EDIT NAMES":"WI-FI SETUP",37,blue);
        label(live.ap,63);
        label("Password / code",86,blue);
        label(live.code,107,mint);
        label("192.168.4.1",135);
        label(live.network,157,blue);
        label("Turn left for QR",179,mint);
    }
    label("Cancel",203,0xffce7d);
    if(input.push || (input.x>=77 && input.x<=163 && input.y>=190))setupWifi(false);
}
}
void setup(){
    Serial.begin(115200);
    touchOk=startBoard();
    canvas.fillScreen(0x061322u);
    label("WATERLINE",105,0x72dcff,2);
    label(build,143);
    showBoard(output.rgb);
    setenv("TZ","UTC0",1);
    tzset();
    protocolOk=panelTests();
    logOk=historyTests();
    mappingOk=networkTests();
    uiOk=uiTests(canvas);
    if(!protocolOk||!mappingOk||!logOk||!uiOk){
        label("Self-test failed",172,0xffb46f);
        showBoard(output.rgb);
        while(true){health();delay(2000);}
    }
    beginEvents(int(esp_reset_reason()));
    if(defaults.begin("wl-start",false)){
        for(int i=0;i<4;++i){
            auto saved=defaults.getUChar(keys[i],starts[i]);
            if(saved>=40 && saved<=104)starts[i]=saved;
        }
    }
    startNetwork();
    beginHistory();
}
void loop(){
    static uint32_t last=0, reported=0;
    Input in=readBoard();
    bool changed=in.turn||in.push||in.x>=0;
    if(changed)actions++;
    if(in.push)pushes++;
    if(in.x>=0)taps++;
    usb();
    pumpExport(privateScreen || live.setup);
    if(millis()-last>=70 || changed){
        syncNetwork(live);
        for(int i=0;i<3;++i)live.heatTo[i]=starts[targetSlot(i,live.extraPool)];
        live.device=deviceHealth();
        last=millis();
        time_t now=time(nullptr);
        live.clockValid=historyTimeValid(now,last);
        updateHistory(live,last,live.clockValid?now:0);
        serviceEvents(live);
        static uint32_t guardUntil=0, waitingSince=0;
        if(refusedAt && last-refusedAt>=2200)refusedAt=0;
        if(refusedAt){
            output={};
            privateScreen=true;
            canvas.fillScreen(0x061322u);
            label("Request not sent",105,0xffce7d);
            label("Check status",133);
        }
        else if(live.setup){waitingSince=0;modal(in);}
        else if(waitingSince && last-waitingSince<12000){
            output={};privateScreen=true;
            canvas.fillScreen(0x061322u);label("Opening setup...",120,0x8de5d9);
        }
        else {
            waitingSince=0;
            if(privateScreen){guardUntil=last+750;privateScreen=false;}
            if(int32_t(guardUntil-last)>0)in={};
            drawUI(canvas,live,in.turn,in.push,in.x,in.y,last,output);
            setSimulating(output.demo);
            if(!output.demo && output.defaultView>=0 && output.defaultView<3 &&
               live.present[output.defaultView] && output.defaultTarget>=40 && output.defaultTarget<=104){
                int i=targetSlot(output.defaultView,live.extraPool);
                int target=output.defaultTarget;
                if(starts[i]!=target && defaults.putUChar(keys[i],target)!=1)refusedAt=last;
                else starts[i]=target;
            }
            if(!output.demo && output.cancelJets)cancelAutoJets();
            if(!output.demo && output.intent.action!=Control::None && !submitControl(live,output.intent)){
                eventLog(EventKind::Refused,output.intent.view,int(output.intent.action));
                refusedAt=last;
            }
            if(!output.demo && output.renameView>=0 && !renameDial(output.renameView,output.rename))refusedAt=last;
            if(!output.demo && (output.startSetup||output.editNames)){
                if(setupWifi(true,output.editNames))waitingSince=last;
                else refusedAt=last;
            }
        }
        showBoard(output.rgb);
        static int brightness=-1;
        if(brightness!=output.brightness){
            brightness=output.brightness;
            ledcWrite(46,188*brightness/100);
        }
        if(last-reported>=5000 && !exporting()){reported=last;if(Serial)health();}
    }
    delay(4);
}
