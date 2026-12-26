#include "connectivity.h"
#include "panel.h"
#include "events.h"
#include "names.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <esp_wifi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <atomic>
#include <algorithm>

namespace {
struct Site {
    uint32_t ip[2]{};
    char id[2][65]{};
};
struct Login { char ssid[33]{}, key[64]{}; };
// Keep the original config prefix byte-identical. The old record is only
// imported on first use, and a commit replaces the complete profile atomically.
struct LegacyConfig { Login login; Site site; char zone[40]="UTC0"; };
struct Config {
    Login login;
    Site site;
    char zone[40]="UTC0";
    uint8_t mask=7;
    bool extra=false;
    char aliases[3][33]{};
};
static_assert(offsetof(Config,mask)==sizeof(LegacyConfig));
bool loadConfig(Preferences& p,Config& c){
    if(p.getBytesLength("profile2")==sizeof(c))
        return p.getBytes("profile2",&c,sizeof(c))==sizeof(c);
    LegacyConfig old;
    if(p.getBytesLength("config")!=sizeof(old) || p.getBytes("config",&old,sizeof(old))!=sizeof(old))return false;
    c.login=old.login;c.site=old.site;strcpy(c.zone,old.zone);
    return true;
}
enum Action { Start, Stop, Retry, Configure, Operate, Rename, EditNames, Commit };
struct Request {
    Action action; Config config; int role=-1;
    char name[33]{};
    Intent intent{};
    uint32_t submitted=0, generation=0;
};
std::atomic<bool> submitting{false},simulating{false};
std::atomic<uint32_t> epoch{0};
std::atomic<bool> closing{false},forgetRequested{false};
std::atomic<bool> cancelRequested{false};
uint32_t writeEpoch=0;
bool allowed(){
    return WiFi.isConnected() && !simulating.load() && epoch.load()==writeEpoch;
}
QueueHandle_t requests;
bool autoAllowed(){
    return allowed() && !cancelRequested.load() && !submitting.load() &&
           !uxQueueMessagesWaiting(requests);
}
SemaphoreHandle_t mutex;
Model shared;
// Only one manual action can be in flight. Retain what the user confirmed
// so a routine refresh during the tap can be compared field by field.
Panel submittedPanel;
Preferences prefs;

struct Guard {
    Guard(){xSemaphoreTake(mutex,portMAX_DELAY);}
    ~Guard(){xSemaphoreGive(mutex);}
};
bool lan(IPAddress ip){
    return ip[0]==10 || (ip[0]==192 && ip[1]==168) ||
           (ip[0]==172 && ip[1]>=16 && ip[1]<=31);
}
int identify(const Site& site, const char* id){
    if(!*id || !strcmp(site.id[0],site.id[1])) return -1;
    return !strcmp(site.id[0],id)?0:!strcmp(site.id[1],id)?1:-1;
}
bool legalLogin(size_t ssid,size_t key){
    return ssid && ssid<=32 && key>=8 && key<=63;
}
// USB can refresh a known installation, never silently rebind it. A new
// device gets the initial layout from the paired commissioning tool.
bool usbProfile(const Config& current,const Config& input,Config& next){
    next=input;
    if(!current.site.id[0][0]&&!current.site.id[1][0])return true;
    next=current;
    next.login=input.login;
    strcpy(next.zone,input.zone);
    for(int role=0;role<2;role++){
        if(!(current.mask&(role?4:1)))continue;
        int pos=identify(input.site,current.site.id[role]);
        if(pos<0)return false;
        next.site.ip[role]=input.site.ip[pos];
    }
    return true;
}
// A name can suggest a role for the owner's review. It never authorizes a binding.
int layoutHint(const Panel& p){
    const char* a=p.body[0].name;
    const char* b=p.body[1].name;
    if(strcasestr(a,"filt") && strcasestr(b,"therap"))return 1;
    if(strcasestr(a,"pool") && strcasestr(b,"spa"))return 0;
    return -1;
}
bool poolOnly(const Panel& p){return p.body[0].id[0] && !p.body[1].id[0];}
bool matchesLayout(const Config& c,int role,const Panel& p){
    if(!role)return (c.mask&1) && ((c.mask&2)?layoutHint(p)==0:poolOnly(p));
    return (c.mask&4) && (c.extra?poolOnly(p):layoutHint(p)==1);
}
void applyLabels(Model& m,const Config& c){
    for(int i=0;i<3;i++)m.present[i]=(c.mask&(1<<i))!=0;
    m.extraPool=c.extra;
    waterline::suggestNames(m);
    for(int i=0;i<3;i++)strcpy(m.names[i],*c.aliases[i]?c.aliases[i]:m.defaultNames[i]);
    if(!waterline::uniqueNames(m.names,m.present))memcpy(m.names,m.defaultNames,sizeof(m.names));
}
struct Candidate {
    Panel panel;
    uint32_t ip=0;
};
// Only explicit setup can create new bindings. No address or property label
// by itself determines a role. Leave colliding and unsupported layouts unbound.
bool resolve(Config& cfg,Model& preview,Candidate* list,int count){
    const bool first=!cfg.site.id[0][0]&&!cfg.site.id[1][0];
    if(!count)return false;
    if(first){
        if(count>2)return false;
        cfg.mask=0;
        cfg.extra=false;
    }
    uint8_t seen=0;
    for(int j=0;j<count;j++){
        auto& p=list[j].panel;
        if(!p.identity[0])return false;
        int role=identify(cfg.site,p.identity);
        if(first){
            role=layoutHint(p);
            if(poolOnly(p)){
                if(count==2 && (poolOnly(list[1-j].panel)||layoutHint(list[1-j].panel)!=0))return false;
                role=count==2?1:0;
                cfg.extra=role==1;
            }
            if(role<0 || (j&& !strcmp(list[0].panel.identity,p.identity)))return false;
            cfg.mask|=role?4:poolOnly(p)?1:3;
            strcpy(cfg.site.id[role],p.identity);
        }else if(role<0)continue;
        if((seen&(1<<role))||!matchesLayout(cfg,role,p))return false;
        cfg.site.ip[role]=list[j].ip;
        preview.panels[role]=p;
        seen|=1<<role;
    }
    const unsigned need=((cfg.mask&1)?1:0)|((cfg.mask&4)?2:0);
    if(!need||seen!=need)return false;
    applyLabels(preview,cfg);
    return true;
}
bool elapsed(uint32_t now,uint32_t due){return int32_t(now-due)>=0;}
// The UI task is the only producer. Reserve a slot for the one physical
// equipment request and report backpressure for every other submission.
bool enqueue(Request& r){
    r.submitted=millis();
    if(r.action==Operate)return xQueueSendToFront(requests,&r,0)==pdTRUE;
    return uxQueueSpacesAvailable(requests)>1 && xQueueSend(requests,&r,0)==pdTRUE;
}
bool send(Action a){Request r{a,{}};return enqueue(r);}

// A single non-UI task owns the Wi-Fi stack, NVS, setup server and TCP sessions.
// No discovered host is trusted before its layout is checked on that connection.
class Worker {
    Config saved{},trial{};
    Model state,review;
    bool usbTrial=false;
    uint32_t checkedAt=0,checkedEpoch=0;
    bool save(const Config& config){
        if(prefs.putBytes("profile2",&config,sizeof(config))!=sizeof(config))return false;
        saved=config;
        applyLabels(state,saved);
        return true;
    }
    int layoutHint(const Panel& p) const {
        int role=identify(saved.site,p.identity);
        return role>=0&&matchesLayout(saved,role,p)?role:-1;
    }
    bool trying=false, connecting=false, online=false, mdnsReady=false;
    uint32_t timeout=0, retryAt=0, backoff=2000, setupUntil=0, pollAt=0, browseAt=0;
    uint32_t extraAt=0;
    bool extraPending=false;
    WebServer web{80};
    String choices;
    uint32_t found[4]{};
    int n=0;
    static constexpr int pendingRole=-1;

    void status(const char* s){strlcpy(state.network,s,sizeof(state.network));}
    void publish(){
        Guard lock;
        shared=state;
    }
#include "actions.inc"
#include "portal.inc"
    void startAP(bool namesOnly=false){
        if(state.setup || trying) return;
        ++epoch;
        forget();invalidateInventories();closing=false;state.usbResult=0;
        if(connecting){connecting=false;WiFi.disconnect(false,false,250);}
        state.namesOnly=namesOnly;
        // One random WPA2 password per session, verified again on form submission.
        uint32_t seed=esp_random();
        snprintf(state.ap,sizeof(state.ap),"Waterline-%04X",unsigned(seed&65535));
        const char* alphabet="ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
        for(int i=0;i<12;i++) state.code[i]=alphabet[esp_random()&31];
        if(!WiFi.softAP(state.ap,state.code,1,0,1,false,WIFI_AUTH_WPA2_PSK,WIFI_CIPHER_TYPE_CCMP)){
            WiFi.AP.end();
            state.namesOnly=false;
            memset(state.code,0,sizeof(state.code));
            status("Setup failed");
            message("Setup failed");
            return;
        }
        setupUntil=millis()+300000;
        state.setup=true;
        status(namesOnly?"Edit on phone":"Scan in progress");
        publish();
        choices="";
        int count=namesOnly?0:WiFi.scanNetworks(false,false,false,180);
        for(int i=0;i<count && i<24;i++){
            String s=WiFi.SSID(i);
            if(s.isEmpty()) continue;
            s.replace("&","&amp;");s.replace("<","&lt;");s.replace(">","&gt;");s.replace("\"","&quot;");
            choices+="<option value=\""+s+"\"></option>";
        }
        WiFi.scanDelete();
        web.begin();
        status("Waiting for phone");
    }
    void stopAP(){
        if(!state.setup) return;
        web.stop();
        WiFi.AP.end();
        state.setup=state.namesOnly=state.phoneJoined=state.reviewing=false;
        memset(state.reviewNames,0,sizeof(state.reviewNames));
        memset(state.code,0,sizeof(state.code));
        choices="";
    }
    void offline(){
        ++epoch;
        if(state.setup || trying)forget();
        else linkInterrupted();
        invalidateInventories();
        extraPending=false;
        online=false;
        state.associated=state.hasIP=state.mdns=false;
        state.candidates=n=0;
        for(auto& p:state.panels) p.result=PanelResult::Disconnected;
        if(mdnsReady){MDNS.end();mdnsReady=false;}
        publish();
    }
    void connect(bool replace){
        offline();
        WiFi.disconnect(false,false,250);
        trying=replace;
        auto& login=replace?trial.login:saved.login;
        if(!login.ssid[0]){connecting=false;status("Wi-Fi setup needed");return;}
        connecting=true;
        status("Connecting");
        WiFi.begin(login.ssid,login.key);
        timeout=millis()+22000;
    }
    void failed(){
        bool replacement=trying;
        if(usbTrial)state.usbResult=2;
        trying=connecting=false;
        trial={};review={};usbTrial=false;
        if(replacement){
            state.reviewing=false;
            memset(state.reviewNames,0,sizeof(state.reviewNames));
            if(!saved.login.ssid[0] && state.setup && !closing && !elapsed(millis(),setupUntil)){
                WiFi.disconnect(false,false,250);
                status("Setup failed. Retry");
                offline(); // Keep this AP and its original five-minute deadline.
                return;
            }
            if(state.setup)stopAP();
            offline();
            message(saved.login.ssid[0]?"Wi-Fi unchanged":"Setup incomplete");
        }
        WiFi.disconnect();
        retryAt=millis()+backoff;
        backoff=std::min<uint32_t>(backoff*2,120000);
        status(replacement?(saved.login.ssid[0]?"Saved Wi-Fi kept":"Setup incomplete"):
               state.associated?"No IP address":"Wi-Fi unavailable");
    }
    void commitTrial(bool phone=false){
        if(!trying || !state.reviewing)return;
        bool ok=!closing && !elapsed(millis(),setupUntil) && WiFi.isConnected() &&
            WiFi.SSID()==trial.login.ssid && checkedEpoch==epoch.load() &&
            millis()-checkedAt<300000 && save(trial);
        if(phone){
            respond(ok?"<p>Equipment confirmed. Your dials are ready.</p>":"<p>Could not verify this network. No changes saved.</p>");
            delay(250);
        }
        if(!ok){failed();return;}
        if(usbTrial)state.usbResult=1;
        trying=usbTrial=false;
        stopAP();
        trial={};review={};
        message("Wi-Fi saved");
        onConnected();
    }
    void onConnected(){
        online=true;connecting=false;
        if(WiFi.SSID()!=saved.login.ssid)forget();
        invalidateInventories();
        extraPending=false;
        backoff=2000;
        pollAt=browseAt=millis();
        status("Connected + IP");
        for(auto& p:state.panels)p.result=PanelResult::Searching;
        publish();
        configTzTime(saved.zone,"pool.ntp.org","time.google.com");
    }
    void validateTrial(){
        if(!WiFi.isConnected() || WiFi.SSID()!=trial.login.ssid){failed();return;}
        checkedEpoch=epoch.load();
        status("Finding controllers");publish();
        browse();
        Candidate list[6];
        int count=0;
        uint32_t ips[6]{};
        int total=n;
        memcpy(ips,found,sizeof(found));
        for(auto ip:trial.site.ip){
            if(ip && std::find(ips,ips+total,ip)==ips+total)ips[total++]=ip;
        }
        bool incomplete=false;
        for(int j=0;j<total;j++){
            if(closing || !WiFi.isConnected() || elapsed(millis(),setupUntil)){failed();return;}
            auto& c=list[count];
            c.ip=ips[j];
            if(readPanel(IPAddress(c.ip),c.panel)==PanelResult::Ok)++count;
            else if(j<n)incomplete=true;
        }
        review={};
        const bool fresh=!trial.site.id[0][0]&&!trial.site.id[1][0];
        if(closing||checkedEpoch!=epoch.load()||!WiFi.isConnected()||
           (fresh&&incomplete)||!resolve(trial,review,list,count)){failed();return;}
        state.reviewing=true;
        memcpy(state.reviewNames,review.names,sizeof(state.reviewNames));
        checkedAt=millis();
        status("Confirm equipment");
        if(usbTrial)commitTrial();
    }
    void link(){
        uint32_t now=millis();
        wifi_ap_record_t ap{};
        bool joined=esp_wifi_sta_get_ap_info(&ap)==ESP_OK;
        bool ip=joined && WiFi.status()==WL_CONNECTED && uint32_t(WiFi.localIP())!=0;
        if(!ip && online){
            offline();retryAt=now+backoff;status("Wi-Fi lost");
        }
        state.associated=joined;
        state.hasIP=ip;
        state.rssi=joined?ap.rssi:0;
        if(state.reviewing){
            if(!ip||epoch.load()!=checkedEpoch)failed();
            return;
        }
        if(connecting && ip){
            connecting=false;
            if(trying)validateTrial();
            else onConnected();
        } else if(connecting && elapsed(now,timeout)) failed();
        else if(connecting && joined && !ip) status("Waiting for IP");
        else if(!online && !connecting && !trying && !state.setup && saved.login.ssid[0] && elapsed(now,retryAt))connect(false);
    }
    void browse(){
        if(!mdnsReady) mdnsReady=MDNS.begin("waterline");
        int count=mdnsReady?MDNS.queryService("http","tcp"):0;
        state.mdns=count>0;
        n=0;
        for(int i=0;i<count && n<4;i++){
            String label=MDNS.hostname(i)+" "+MDNS.instanceName(i);
            label.toLowerCase();
            if(label.indexOf("pentair")<0 && label.indexOf("intellicenter")<0)continue;
            IPAddress ip=MDNS.address(i);
            if(!lan(ip))continue;
            bool dup=false;
            for(int j=0;j<n;j++)dup|=found[j]==uint32_t(ip);
            if(!dup)found[n++]=ip;
        }
        state.candidates=n;
        browseAt=millis()+300000;
    }
    // The normal round still verifies both roles every 15 s. Only insert
    // a Master Spa sample halfway through a round near the jet transition.
    void poll(bool extra=false){
        extraPending=false;
        uint32_t started=millis();
        if(extra && (!fastPollNeeded() || !address[1] || started-state.panels[1].sampledMs<3500 ||
                     elapsed(started+3500,pollAt)))return;
        uint32_t generation=epoch.load();
        if(!extra){
            pollAt=started+15000;
            if(elapsed(started,browseAt))browse();
        }
        uint32_t candidates[6]{};
        int count=0;
        if(extra)candidates[count++]=address[1];
        else{
            count=n;
            memcpy(candidates,found,n*sizeof(uint32_t));
            for(uint32_t ip:saved.site.ip){
                bool dup=false;
                for(int j=0;j<count;j++)dup|=candidates[j]==ip;
                if(ip && !dup)candidates[count++]=ip;
            }
        }
        PanelResult outcome[2]={PanelResult::Searching,PanelResult::Searching};
        uint32_t duration[2]{}, nextAddress[2]{};
        bool seen[2]{};
        bool required[]={!extra && bool(saved.mask&1),bool(saved.mask&4)};
        for(int j=0;j<count;j++){
            if(uxQueueMessagesWaiting(requests)||forgetRequested.load()||cancelRequested.load()){
                pollAt=millis();
                return;
            }
            if(!extra && j>=n && (seen[0]||!required[0]) && (seen[1]||!required[1]))break;
            if(!WiFi.isConnected())return;
            uint32_t ip=candidates[j];
            int hint=extra?1:ip==address[0]?0:ip==address[1]?1:
                     ip==saved.site.ip[0]?0:ip==saved.site.ip[1]?1:-1;
            Panel p;
            uint32_t began=millis();
            bool known=hint>=0 && address[hint]==ip && state.generation==generation &&
                       state.panels[hint].result==PanelResult::Ok;
            auto result=known?monitorPanel(IPAddress(ip),p,hint):readPanel(IPAddress(ip),p);
            uint32_t took=millis()-began;
            if(hint>=0 && !seen[hint])duration[hint]=took;
            if(result!=PanelResult::Ok){
                if(hint>=0&&!seen[hint])outcome[hint]=result;
                continue;
            }
            int role=identify(saved.site,p.identity);
            if(role<0 || !matchesLayout(saved,role,p) || (extra && role!=1)){
                if(hint>=0&&!seen[hint])outcome[hint]=PanelResult::Ambiguous;
                continue;
            }
            if(seen[role]) {outcome[role]=PanelResult::Ambiguous;continue;}
            seen[role]=true;
            duration[role]=took;
            nextAddress[role]=ip;
            p.controllable &= layoutHint(p)==role;
            p.sampledMs=millis();
            p.result=outcome[role]=PanelResult::Ok;
            // Stage the round until duplicates and epoch changes are ruled out.
            // No phone setup can be in progress while the worker polls.
            review.panels[role]=p;
        }
        if(generation!=epoch.load()){linkInterrupted();pollAt=millis();return;}
        for(int i=0;i<2;i++){
            if(!required[i])continue;
            if(!seen[i] && outcome[i]==PanelResult::Searching && address[i])
                outcome[i]=PanelResult::Disconnected;
            if(outcome[i]==PanelResult::Ok){
                state.panels[i]=review.panels[i];
                address[i]=nextAddress[i];
            }else{
                state.panels[i].controllable=false;
                invalidateInventories(i);
                browseAt=pollAt;
            }
            state.panels[i].result=outcome[i];
            eventLog(EventKind::Poll,i,int(outcome[i]),duration[i],state.rssi);
        }
        if(!extra && elapsed(millis()+1000,pollAt))pollAt=millis()+1000;
        applyLabels(state,saved);
        state.generation=generation;
        afterPoll();
        if(!extra && fastPollNeeded()){
            extraAt=started+7500;
            extraPending=true;
        }
        publish();
    }
    void handle(Request& r){
        switch(r.action){
        case Operate:
            writeEpoch=r.generation;
            if(allowed() && r.generation==state.generation && waterline::timely(r.intent.action,millis()-r.submitted) &&
               waterline::sameState(submittedPanel,state.panels[r.intent.view==2],state.extraPool&&r.intent.view==2?0:r.intent.view,r.intent.action))
                perform(r.intent);
            else {
                if(r.intent.view==2&&(r.intent.action==Control::Stop||r.intent.action==Control::JetsOff))cancelSession();
                eventLog(EventKind::Refused,r.intent.view,int(r.intent.action),r.intent.value);
                state.lastView=r.intent.view;state.controlResult=2;
                message(r.intent.action==Control::Stop||r.intent.action==Control::JetsOff?"Check Pentair app":"State changed");
            }
            submitting=false;
            publish();
            break;
        case Start:case EditNames:
            if(!simulating.load() && millis()-r.submitted<11000)startAP(r.action==EditNames);
            else message("Retry setup");
            break;
        case Commit:commitTrial();break;
        case Rename:{
            int i=r.role;
            if(i<0||i>2||!state.present[i]||state.setup||simulating.load())break;
            Model& candidate=review;
            candidate=state;
            if(!waterline::normalizeName(candidate.names[i],r.name)||
               !waterline::uniqueNames(candidate.names,candidate.present)){message("Check dial name");break;}
            Config next=saved;
            strcpy(next.aliases[i],strcmp(candidate.names[i],candidate.defaultNames[i])?candidate.names[i]:"");
            message(save(next)?"Name saved":"Save failed");
            break;
        }
        case Stop:
            stopAP();
            if(trying)failed();
            else status(online?"Connected + IP":"Setup closed");
            pollAt=millis();
            break;
        case Retry:
            if(saved.login.ssid[0]&&!trying&&!state.setup){forget();connect(false);}
            break;
        case Configure:
            if(!trying && state.setup && !state.namesOnly && !closing){
                if(!usbProfile(saved,r.config,trial)){
                    trial={};state.usbResult=2;status("Check equipment");
                    break;
                }
                state.usbResult=0;usbTrial=true;connect(true);
            }
            break;
        }
    }
public:
    void run(){
        prefs.begin("waterline",false);
        if(loadConfig(prefs,saved))applyLabels(state,saved);
        WiFi.persistent(false);
        WiFi.onEvent([](arduino_event_id_t){++epoch;}, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
        WiFi.mode(WIFI_STA);
        WiFi.setAutoReconnect(false);
        web.on("/",HTTP_GET,[this]{page();});
        web.on("/join",HTTP_POST,[this]{join();});
        web.on("/save",HTTP_POST,[this]{savePage();});
        if(saved.login.ssid[0])connect(false);
        else startAP();
        for(;;){
            Request r{};
            // Cancellation is independent of queue capacity, including
            // when a long TCP transaction or Wi-Fi scan is in flight.
            if(closing.load() && state.setup){Request stop{Stop,{}};handle(stop);}
            if(forgetRequested.exchange(false)){forget();pollAt=millis();}
            if(cancelRequested.exchange(false) && state.warming){
                cancelSession();
                jetsNote("Auto jets cancelled");
            }
            expireAutomation();
            while(xQueueReceive(requests,&r,0))handle(r);
            if(state.setup){
                state.phoneJoined=WiFi.softAPgetStationNum()>0;
                web.handleClient();
                if(elapsed(millis(),setupUntil)){Request stop{Stop,{}};handle(stop);}
            }
            link();
            if(online && state.generation!=epoch.load()){
                linkInterrupted();
                invalidateInventories();
                extraPending=false;
                state.generation=epoch.load();
                for(auto& p:state.panels){
                    p.controllable=false;
                    p.result=PanelResult::Searching;
                }
                pollAt=browseAt=millis();
            }
            if(state.feedback[0] && elapsed(millis(),feedbackUntil))state.feedback[0]=0;
            publish();
            if(online&&!state.setup){
                if(elapsed(millis(),pollAt))poll();
                else if(extraPending && elapsed(millis(),extraAt))poll(true);
            }
            delay(25);
        }
    }
};
}

void startNetwork(){
    mutex=xSemaphoreCreateMutex();
    requests=xQueueCreate(3,sizeof(Request));
    Preferences settings;
    if(settings.begin("waterline",true)){
        Config saved{};
        if(loadConfig(settings,saved)){
            setenv("TZ",saved.zone,1);
            tzset();
        }
        settings.end();
    }
    xTaskCreatePinnedToCore([](void*){static Worker worker;worker.run();},"reader",40960,nullptr,1,nullptr,0);
}
void syncNetwork(Model& m){
    Guard lock;
    m=shared;
    m.busy |= submitting.load();
}
void setSimulating(bool demo){
    if(simulating.exchange(demo)!=demo){++epoch;forgetRequested=true;}
}
void cancelAutoJets(){cancelRequested=true;}
bool submitControl(const Model& m,Intent intent){
    if(intent.view<0 || intent.view>2 || intent.action==Control::None ||
       simulating.load() || !m.present[intent.view] || m.setup || m.busy || !m.hasIP)return false;
    const Panel& p=m.panels[intent.view==2];
    if(p.result!=PanelResult::Ok || !p.controllable || millis()-p.sampledMs>45000 ||
       submitting.exchange(true))return false;
    Request r{Operate,{}};
    r.intent=intent;
    r.generation=m.generation;
    submittedPanel=p;
    if(enqueue(r))return true;
    submitting=false;
    return false;
}
bool setupWifi(bool open,bool namesOnly){
    if(!open){closing=true;return true;}
    return send(namesOnly?EditNames:Start);
}
bool renameDial(int view,const char* name){
    Request r{Rename,{},view};
    strlcpy(r.name,name,sizeof(r.name));
    return enqueue(r);
}
bool confirmTrial(){return send(Commit);}
bool reconnectWifi(){return send(Retry);}
bool provision(const char* line){
    JsonDocument doc;
    if(deserializeJson(doc,line))return false;
    Request r{Configure,{}};
    const char* ssid=doc["ssid"]|"", *key=doc["key"]|"";
    if(!legalLogin(strlen(ssid),strlen(key)))return false;
    strcpy(r.config.login.ssid,ssid);
    strcpy(r.config.login.key,key);
    Site& site=r.config.site;
    const char* zone=doc["zone"]|"UTC0";
    if(strlen(zone)>=sizeof(r.config.zone) ||
       strspn(zone,"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789+-,.:")!=strlen(zone))return false;
    strcpy(r.config.zone,zone);
    for(int i=0;i<2;i++){
        IPAddress ip;
        const char* hash=doc["id"][i]|"";
        if(!ip.fromString(doc["ip"][i]|"") || !lan(ip) || strlen(hash)!=64 ||
           strspn(hash,"0123456789abcdef")!=64)return false;
        site.ip[i]=ip;
        strcpy(site.id[i],hash);
    }
    if(site.ip[0]==site.ip[1] || identify(site,site.id[0])!=0)return false;
    return enqueue(r);
}

#include "../test/discovery.inc"
bool networkTests(){
    if(!discoveryTests())return false;
    Site s{};
    strcpy(s.id[0],"A");strcpy(s.id[1],"B");
    if(identify(s,"B")!=1 || identify(s,"A")!=0 || identify(s,"X")!=-1)return false;
    strcpy(s.id[0],"B");
    Panel fixture;
    if(layoutHint(fixture)!=-1)return false;
    strcpy(fixture.body[0].name,"Filtration");
    strcpy(fixture.body[1].name,"Therapy");
    return layoutHint(fixture)==1 && identify(s,"B")==-1 && !legalLogin(0,8) && !legalLogin(4,7) &&
           legalLogin(32,63) && !legalLogin(33,8) && elapsed(20,UINT32_MAX-10);
}
