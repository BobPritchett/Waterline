#include <Arduino.h>
#include <esp_partition.h>
#include <esp_timer.h>
#include <atomic>
#include "event_store.h"
#include "history.h"

namespace {
using diagnostic::Record;
using Journal=diagnostic::Store<256>;
Journal journal;
struct Flash {
    const esp_partition_t* part=nullptr;
    bool erase(int n){return esp_partition_erase_range(part,n*4096,4096)==ESP_OK;}
    bool put(int n,const Record& r){return esp_partition_write(part,n*sizeof(r),&r,sizeof(r))==ESP_OK;}
    bool get(int n,Record& r){return esp_partition_read(part,n*sizeof(r),&r,sizeof(r))==ESP_OK;}
} flash;
bool writable=false;
QueueHandle_t queue=nullptr;
std::atomic<unsigned> dropped{0};
std::atomic<bool> synced{false};
uint32_t uptime(){return uint32_t(esp_timer_get_time()/1000000);}

bool mountJournal(){
    // Match the known application layout, then register the unused region in
    // RAM. The SDK checks chip size and overlap, including future partitions.
    const auto* log=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
        static_cast<esp_partition_subtype_t>(0x40),"waterlog");
    if(!log || log->address!=0xc00000 || log->size!=0x200000 || log->encrypted)return false;
    constexpr int size=Journal::slots*sizeof(Record);
    constexpr auto subtype=static_cast<esp_partition_subtype_t>(0x41);
    const auto* part=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,subtype,"wlevents");
    if(!part && esp_partition_register_external(nullptr,0xe00000,size,"wlevents",
        ESP_PARTITION_TYPE_DATA,subtype,&part)!=ESP_OK)return false;
    if(part->address!=0xe00000 || part->size!=size || part->encrypted)return false;
    const void* image=nullptr;
    esp_partition_mmap_handle_t handle;
    if(esp_partition_mmap(part,0,size,ESP_PARTITION_MMAP_DATA,&image,&handle)!=ESP_OK)return false;
    bool valid=journal.recover(static_cast<const Record*>(image));
    esp_partition_munmap(handle);
    if(valid)flash.part=part;
    return valid;
}

void observe(const Model& m){
    static int link=-1;
    static uint32_t memoryAt=0,lastState[4]{};
    static int modes[4]={-1,-1,-1,-1}, targets[4]{};
    const uint32_t now=millis();
    int current=m.hasIP?2:m.associated?1:0;
    if(link!=current){
        link=current;
        eventLog(EventKind::Link,-1,link,m.rssi);
    }
    if(synced.exchange(m.clockValid)!=m.clockValid)
        eventLog(EventKind::Clock,-1,m.clockValid);
    if(!memoryAt || now-memoryAt>=300000){
        memoryAt=now;
        eventLog(EventKind::Memory,-1,m.device.freeBytes,m.device.minimumBytes,m.device.fragmentation());
    }
    if(m.setup)return;
    for(int i=0;i<4;++i){
        const Panel& p=m.panels[i/2];
        const Body& b=p.body[i%2];
        if(p.result!=PanelResult::Ok || now-p.sampledMs>30000 || !b.id[0])continue;
        // Upper bytes store mode and demand codes, offset by one for unknown.
        int state=int(b.active)+2*b.enabled+4*p.spaFlow+8*p.blowerOn+
                  256*(1+b.mode)+65536*(1+b.heatMode);
        auto tenth=[&](float val){return isfinite(val)?int(roundf(10*p.fahrenheit(val))):-32768;};
        int target=tenth(b.target);
        if(modes[i]!=state || targets[i]!=target || now-lastState[i]>=300000){
            eventLog(EventKind::Body,i,state,target,b.active?tenth(b.temp):-32768);
            modes[i]=state;targets[i]=target;lastState[i]=now;
        }
    }
}

struct Stream {
    bool active=false, history=false;
    int pos=0,end=0,count=0,origin=0,expected=0;
    uint32_t seq=0,lastProgress=0;
} stream;
const char* modeNames[]={"pool","spa","filtration","therapy"};
const char* kinds[]={"","boot","link","poll","command","result","jets","body","memory","clock","refused","dropped"};
void decimal(char (&s)[16],float n){
    if(isfinite(n))snprintf(s,sizeof(s),"%.1f",n);
    else s[0]=0;
}
void failExport(){
    stream.active=false;
    Serial.println("WL EXPORT ABORT");
}
}

void eventLog(EventKind kind,int role,int a,int b,int c){
    if(!queue)return;
    if(kind==EventKind::Poll && role>=0 && role<=1){
        // Called only by the network worker. Keep changes, slow reads and
        // periodic samples, including continued failures, at bounded frequency.
        static int previous[2]={-1,-1};
        static uint32_t when[2]{};
        uint32_t now=millis();
        if(previous[role]==a && now-when[role]<((a||b>=3000)?60000u:300000u))return;
        previous[role]=a;when[role]=now;
    }
    Record r;
    r.kind=kind;r.role=role;r.a=a;r.b=b;r.c=c;r.uptime=uptime();
    r.utc=synced.load()?uint32_t(time(nullptr)):0;
    if(!xQueueSend(queue,&r,0))++dropped;
}
unsigned eventsDropped(){return dropped.load();}
void beginEvents(int reset){
    writable=mountJournal();
    if(writable)queue=xQueueCreate(48,sizeof(Record));
    writable=writable && queue;
    eventLog(EventKind::Boot,-1,reset);
}
void serviceEvents(Model& m){
    if(writable){
        observe(m);
        static unsigned reported=0;
        Record r;
        for(int i=0;i<4 && xQueueReceive(queue,&r,0);++i){
            if(!journal.append(flash,r)){writable=false;break;}
        }
        if(reported!=dropped.load()){
            reported=dropped.load();
            eventLog(EventKind::Dropped,-1,reported);
        }
    }
    m.events=journal.count;
    m.eventStorage=writable;
}

bool exporting(){return stream.active;}
void startExport(bool history){
    if(stream.active || (!history && !flash.part)){failExport();return;}
    stream={};
    stream.active=true;stream.history=history;stream.lastProgress=millis();
    stream.end=history?beginHistoryExport()*4:Journal::slots;
    stream.origin=journal.head;
    stream.expected=journal.count;
    stream.seq=journal.seq;
    Serial.println(history?"WL EXPORT HISTORY":"WL EXPORT EVENTS");
}
// Bound the amount of work per UI loop. No flash write or panel request is
// triggered by a download. Abort if an unread row is lost.
void pumpExport(bool privateScreen){
    if(!stream.active)return;
    if(!Serial){stream.active=false;return;}
    if(privateScreen || millis()-stream.lastProgress>5000){
        failExport();return;
    }
    int lines=0;
    const uint32_t began=micros();
    for(int i=0;i<96 && lines<64 && stream.pos<stream.end && micros()-began<5000;++i){
        if(Serial.availableForWrite()<80)return;
        int n=stream.pos++;
        stream.lastProgress=millis();
        if(stream.history){
            int mode=n%4,demand;
            uint32_t minute;
            float water,air,target;
            auto result=historySample(n/4,minute,mode,water,air,target,demand);
            if(result==HistoryRead::Overwritten){failExport();return;}
            if(result==HistoryRead::Missing)continue;
            char w[16],a[16],t[16];
            decimal(w,water);decimal(a,air);decimal(t,target);
            Serial.printf("WL ROW %lu,%s,%s,%s,%s,%s\n",(unsigned long)minute,
                modeNames[mode],w,a,t,demand<0?"":demand?"1":"0");
        }else{
            int slot=(stream.origin+n)%Journal::slots;
            if(!journal.used[slot/Journal::per]){
                stream.pos+=min(Journal::per-1-slot%Journal::per,stream.end-stream.pos);
                continue;
            }
            Record r;
            if(!flash.get(slot,r)){failExport();return;}
            if(!r.valid() || r.sequence>stream.seq)continue;
            if(unsigned(r.kind)>=sizeof(kinds)/sizeof(*kinds)){failExport();return;}
            Serial.printf("WL ROW %lu,%lu,%lu,%s,%d,%d,%d,%d\n",(unsigned long)r.sequence,
                (unsigned long)r.utc,(unsigned long)r.uptime,kinds[int(r.kind)],int(r.role),
                int(r.a),int(r.b),int(r.c));
        }
        ++lines;++stream.count;
    }
    if(stream.pos>=stream.end){
        if(!stream.history && stream.count!=stream.expected){failExport();return;}
        Serial.printf("WL END %d\n",stream.count);
        stream.active=false;
    }
}
